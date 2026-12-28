#!/usr/bin/env python3
"""Automated performance & memory-safety benchmark for NamiFlow (nami-inertia-kanban).

Uses Python 3 stdlib only. Generates docs/BENCHMARK.md as the single report.
"""

from __future__ import annotations

import argparse
import concurrent.futures
import datetime as dt
import gzip
import hashlib
import http.cookiejar
import json
import os
import platform
import re
import shutil
import signal
import socket
import subprocess
import sys
import tempfile
import time
import urllib.error
import urllib.request
from dataclasses import dataclass
from pathlib import Path
from typing import Dict, List, Optional, Tuple

REPO_ROOT = Path(__file__).resolve().parent.parent
FRONTEND_DIR = REPO_ROOT / "frontend"
PUBLIC_DIR = REPO_ROOT / "public"
MANIFEST_PATH = PUBLIC_DIR / ".vite" / "manifest.json"
BINARY_PATH = REPO_ROOT / "nami-kanban"
REPORT_PATH = REPO_ROOT / "docs" / "BENCHMARK.md"


@dataclass
class BenchResult:
    name: str
    method: str
    path: str
    expected_status: int
    tool: str
    rps: float
    p50_ms: float
    p95_ms: float
    p99_ms: float
    error_rate_pct: float
    total_requests: int
    errors: int
    note: str = ""
    status_dist: str = ""
    error_dist: str = ""


def run_cmd(
    cmd: List[str],
    cwd: Optional[Path] = None,
    env: Optional[Dict[str, str]] = None,
    check: bool = True,
    capture: bool = True,
) -> subprocess.CompletedProcess[str]:
    return subprocess.run(
        cmd,
        cwd=str(cwd) if cwd else None,
        env=env,
        check=check,
        text=True,
        stdout=subprocess.PIPE if capture else None,
        stderr=subprocess.PIPE if capture else None,
    )


def first_cmd_version(cmd: List[str]) -> str:
    try:
        res = run_cmd(cmd, check=False)
        out = (res.stdout or res.stderr or "").strip().splitlines()
        return out[0].strip() if out else "unknown"
    except FileNotFoundError:
        return "not installed"


def get_git_sha() -> str:
    try:
        res = run_cmd(["git", "rev-parse", "--short", "HEAD"], cwd=REPO_ROOT, check=False)
        if res.returncode == 0 and res.stdout.strip():
            return res.stdout.strip()
    except Exception:
        pass
    return "uncommitted"


def get_cpu_model() -> str:
    cpuinfo = Path("/proc/cpuinfo")
    if cpuinfo.exists():
        for line in cpuinfo.read_text(errors="replace").splitlines():
            if line.lower().startswith("model name"):
                parts = line.split(":", 1)
                if len(parts) == 2:
                    return parts[1].strip()
    try:
        res = run_cmd(["sysctl", "-n", "machdep.cpu.brand_string"], check=False)
        if res.returncode == 0 and res.stdout.strip():
            return res.stdout.strip()
    except Exception:
        pass
    return platform.processor() or "unknown"


def get_total_ram_gib() -> float:
    meminfo = Path("/proc/meminfo")
    if meminfo.exists():
        for line in meminfo.read_text(errors="replace").splitlines():
            if line.startswith("MemTotal:"):
                kib = int(line.split()[1])
                return kib / (1024 * 1024)
    try:
        res = run_cmd(["sysctl", "-n", "hw.memsize"], check=False)
        if res.returncode == 0 and res.stdout.strip().isdigit():
            return int(res.stdout.strip()) / (1024 ** 3)
    except Exception:
        pass
    return 0.0


def get_process_rss_kib(pid: int) -> Optional[int]:
    status_file = Path(f"/proc/{pid}/status")
    if status_file.exists():
        for line in status_file.read_text(errors="replace").splitlines():
            if line.startswith("VmRSS:"):
                parts = line.split()
                if len(parts) >= 2 and parts[1].isdigit():
                    return int(parts[1])
    try:
        res = run_cmd(["ps", "-o", "rss=", "-p", str(pid)], check=False)
        if res.returncode == 0 and res.stdout.strip().isdigit():
            return int(res.stdout.strip())
    except Exception:
        pass
    return None


def find_free_port() -> int:
    with socket.socket(socket.AF_INET, socket.SOCK_STREAM) as sock:
        sock.bind(("127.0.0.1", 0))
        return int(sock.getsockname()[1])


def wait_for_health(base_url: str, proc: subprocess.Popen[bytes], timeout_s: float = 15.0) -> float:
    t0 = time.perf_counter()
    deadline = t0 + timeout_s
    health_url = f"{base_url}/health"
    while time.perf_counter() < deadline:
        if proc.poll() is not None:
            raise RuntimeError(f"Server exited prematurely with code {proc.returncode}")
        try:
            with urllib.request.urlopen(health_url, timeout=1.0) as resp:
                if resp.status == 200:
                    return (time.perf_counter() - t0) * 1000.0
        except Exception:
            time.sleep(0.02)
    raise TimeoutError(f"Server did not become healthy within {timeout_s}s")


def dir_size_bytes(path: Path) -> int:
    if not path.exists():
        return 0
    return sum(p.stat().st_size for p in path.rglob("*") if p.is_file())


def file_gzip_bytes(path: Path) -> int:
    if not path.exists():
        return 0
    return len(gzip.compress(path.read_bytes(), compresslevel=9))


def format_bytes(n: int) -> str:
    if n >= 1024 * 1024:
        return f"{n / (1024 * 1024):.2f} MiB ({n:,} B)"
    if n >= 1024:
        return f"{n / 1024:.2f} KiB ({n:,} B)"
    return f"{n} B"


def percentile(sorted_vals: List[float], pct: float) -> float:
    if not sorted_vals:
        return 0.0
    if len(sorted_vals) == 1:
        return sorted_vals[0]
    rank = (pct / 100.0) * (len(sorted_vals) - 1)
    lo = int(rank)
    hi = min(lo + 1, len(sorted_vals) - 1)
    frac = rank - lo
    return sorted_vals[lo] * (1.0 - frac) + sorted_vals[hi] * frac


def parse_wrk_latency_ms(raw: str) -> float:
    raw = raw.strip().lower()
    m = re.match(r"^([0-9.]+)\s*(us|ms|s|m)$", raw)
    if not m:
        return 0.0
    val = float(m.group(1))
    unit = m.group(2)
    if unit == "us":
        return val / 1000.0
    if unit == "ms":
        return val
    if unit == "s":
        return val * 1000.0
    if unit == "m":
        return val * 60000.0
    return val


def load_manifest_info() -> Tuple[str, str, List[str]]:
    raw = MANIFEST_PATH.read_text(encoding="utf-8")
    version = hashlib.sha256(raw.encode("utf-8")).hexdigest()[:16]
    data = json.loads(raw)
    entry = data.get("src/main.tsx") or next(iter(data.values()))
    js_file = entry["file"]
    css_files = list(entry.get("css", []))
    return version, js_file, css_files


def build_project(skip_build: bool) -> None:
    if skip_build:
        if not BINARY_PATH.exists() or not MANIFEST_PATH.exists():
            raise RuntimeError("--skip-build set, but nami-kanban or public/.vite/manifest.json is missing")
        return

    print("[build] Building frontend (npm ci && npm run build)...")
    run_cmd(["npm", "ci"], cwd=FRONTEND_DIR, capture=False)
    run_cmd(["npm", "run", "build"], cwd=FRONTEND_DIR, capture=False)

    print("[build] Building Nami release binary...")
    run_cmd(
        ["nami", "build", "--release", "main.nm", "-I", ".", "-o", "nami-kanban"],
        cwd=REPO_ROOT,
        capture=False,
    )


class NoRedirect(urllib.request.HTTPRedirectHandler):
    def redirect_request(self, req, fp, code, msg, headers, newurl):
        return None


def setup_auth_and_issue(base_url: str, asset_version: str) -> Tuple[str, str, str, int]:
    cj = http.cookiejar.CookieJar()
    opener = urllib.request.build_opener(urllib.request.HTTPCookieProcessor(cj), NoRedirect())

    # 1. GET /login to acquire XSRF-TOKEN cookie
    with opener.open(f"{base_url}/login", timeout=5) as resp:
        assert resp.status == 200, f"GET /login failed: {resp.status}"

    def cookie_val(name: str) -> str:
        for c in cj:
            if c.name == name:
                return c.value
        return ""

    xsrf = cookie_val("XSRF-TOKEN")
    if not xsrf:
        raise RuntimeError("Missing XSRF-TOKEN cookie after GET /login")

    # 2. POST /register (JSON) to create benchmark user & get nami_session
    reg_payload = json.dumps(
        {
            "name": "Benchmark Runner",
            "email": "bench@namiflow.dev",
            "password": "bench-password-123",
        }
    ).encode("utf-8")
    req = urllib.request.Request(
        f"{base_url}/register",
        data=reg_payload,
        method="POST",
        headers={
            "Content-Type": "application/json",
            "X-XSRF-TOKEN": xsrf,
        },
    )
    try:
        resp = opener.open(req, timeout=5)
        status_code = resp.status
    except urllib.error.HTTPError as e:
        status_code = e.code
    if status_code not in (200, 303):
        raise RuntimeError(f"POST /register unexpected status: {status_code}")

    session = cookie_val("nami_session")
    xsrf = cookie_val("XSRF-TOKEN") or xsrf
    if not session:
        raise RuntimeError("Missing nami_session cookie after POST /register")

    # 3. Seed 1 issue via POST /issues
    issue_payload = json.dumps(
        {
            "title": "Benchmark Target Issue",
            "description": "Used by scripts/bench.py PATCH /issues/:id load test.",
            "status": "todo",
            "priority": "medium",
        }
    ).encode("utf-8")
    req_issue = urllib.request.Request(
        f"{base_url}/issues",
        data=issue_payload,
        method="POST",
        headers={
            "Content-Type": "application/json",
            "X-XSRF-TOKEN": xsrf,
        },
    )
    try:
        resp = opener.open(req_issue, timeout=5)
        st_issue = resp.status
    except urllib.error.HTTPError as e:
        st_issue = e.code
    if st_issue not in (200, 303):
        raise RuntimeError(f"POST /issues unexpected status: {st_issue}")

    # 4. Read back issue id via Inertia JSON GET /board
    req_board = urllib.request.Request(
        f"{base_url}/board",
        method="GET",
        headers={
            "X-Inertia": "true",
            "X-Inertia-Version": asset_version,
        },
    )
    with opener.open(req_board, timeout=5) as resp:
        assert resp.status == 200, f"GET /board XHR failed: {resp.status}"
        board_json = json.loads(resp.read().decode("utf-8"))
    issues = board_json.get("props", {}).get("issues", [])
    if not issues:
        raise RuntimeError("Expected at least 1 seeded issue on /board")
    issue_id = int(issues[0]["id"])
    cookie_header = f"nami_session={session}; XSRF-TOKEN={xsrf}"
    return cookie_header, xsrf, session, issue_id


def run_oha_bench(
    name: str,
    method: str,
    url: str,
    path_label: str,
    headers: Dict[str, str],
    body: Optional[str],
    expected_status: int,
    duration_s: int,
    concurrency: int,
) -> BenchResult:
    cmd = [
        "oha",
        "--no-tui",
        "--output-format",
        "json",
        "-z",
        f"{duration_s}s",
        "-c",
        str(concurrency),
        "--redirect",
        "0",
        "-m",
        method,
    ]
    for k, v in headers.items():
        cmd += ["-H", f"{k}: {v}"]
    if body is not None:
        cmd += ["-d", body]
    cmd.append(url)

    res = run_cmd(cmd, check=False)
    if res.returncode != 0:
        raise RuntimeError(f"oha failed for {name}: {res.stderr.strip()}")
    data = json.loads(res.stdout)
    summary = data.get("summary", {})
    lat = data.get("latencyPercentiles", {})
    dist = data.get("statusCodeDistribution", {})
    err_dist = data.get("errorDistribution", {})

    total_ok = int(dist.get(str(expected_status), 0))
    total_err_dist = sum(int(v) for v in err_dist.values()) if isinstance(err_dist, dict) else 0
    total_all = sum(int(v) for v in dist.values()) + total_err_dist
    total_all = max(total_all, total_ok)
    errors = max(0, total_all - total_ok)
    err_rate = (errors / total_all * 100.0) if total_all > 0 else 100.0

    status_summary = ", ".join(f"{k}: {v}" for k, v in sorted(dist.items())) if dist else "none"
    error_summary = (
        ", ".join(f"{k}: {v}" for k, v in sorted(err_dist.items()))
        if isinstance(err_dist, dict) and err_dist
        else "none"
    )

    # oha JSON percentiles are in seconds
    return BenchResult(
        name=name,
        method=method,
        path=path_label,
        expected_status=expected_status,
        tool="oha",
        rps=float(summary.get("requestsPerSec", 0.0)),
        p50_ms=float(lat.get("p50", 0.0)) * 1000.0,
        p95_ms=float(lat.get("p95", 0.0)) * 1000.0,
        p99_ms=float(lat.get("p99", 0.0)) * 1000.0,
        error_rate_pct=err_rate,
        total_requests=total_all,
        errors=errors,
        status_dist=status_summary,
        error_dist=error_summary,
    )


def run_wrk_bench(
    name: str,
    method: str,
    url: str,
    path_label: str,
    headers: Dict[str, str],
    body: Optional[str],
    expected_status: int,
    duration_s: int,
    concurrency: int,
) -> BenchResult:
    threads = max(1, min(4, concurrency))
    lua_file: Optional[Path] = None
    try:
        cmd = ["wrk", "-t", str(threads), "-c", str(concurrency), "-d", f"{duration_s}s", "--latency"]
        for k, v in headers.items():
            cmd += ["-H", f"{k}: {v}"]

        with tempfile.NamedTemporaryFile("w", suffix=".lua", delete=False) as tf:
            lua_file = Path(tf.name)
            body_esc = (body or "").replace("\\", "\\\\").replace('"', '\\"')
            if body is not None:
                tf.write(
                    f'wrk.method = "{method}"\n'
                    f'wrk.body = "{body_esc}"\n'
                )
            else:
                tf.write(f'wrk.method = "{method}"\n')
            tf.write(
                "function done(summary, latency, requests)\n"
                '  io.write(string.format("SUMMARY_REQUESTS=%d\\n", summary.requests))\n'
                '  io.write(string.format("SUMMARY_ERR_STATUS=%d\\n", summary.errors.status))\n'
                '  io.write(string.format("SUMMARY_ERR_CONNECT=%d\\n", summary.errors.connect))\n'
                '  io.write(string.format("SUMMARY_ERR_READ=%d\\n", summary.errors.read))\n'
                '  io.write(string.format("SUMMARY_ERR_WRITE=%d\\n", summary.errors.write))\n'
                '  io.write(string.format("SUMMARY_ERR_TIMEOUT=%d\\n", summary.errors.timeout))\n'
                '  io.write(string.format("LAT_P50_US=%.2f\\n", latency:percentile(50)))\n'
                '  io.write(string.format("LAT_P95_US=%.2f\\n", latency:percentile(95)))\n'
                '  io.write(string.format("LAT_P99_US=%.2f\\n", latency:percentile(99)))\n'
                "end\n"
            )
        cmd += ["-s", str(lua_file), url]
        res = run_cmd(cmd, check=False)
        out = res.stdout or ""
        if res.returncode != 0 and "Requests/sec" not in out:
            raise RuntimeError(f"wrk failed for {name}: {res.stderr.strip()}")

        m_rps = re.search(r"Requests/sec:\s*([0-9.]+)", out)
        m_req = re.search(r"SUMMARY_REQUESTS=(\d+)", out)
        m_es = re.search(r"SUMMARY_ERR_STATUS=(\d+)", out)
        m_ec = re.search(r"SUMMARY_ERR_CONNECT=(\d+)", out)
        m_er = re.search(r"SUMMARY_ERR_READ=(\d+)", out)
        m_ew = re.search(r"SUMMARY_ERR_WRITE=(\d+)", out)
        m_et = re.search(r"SUMMARY_ERR_TIMEOUT=(\d+)", out)
        m_p50 = re.search(r"LAT_P50_US=([0-9.]+)", out)
        m_p95 = re.search(r"LAT_P95_US=([0-9.]+)", out)
        m_p99 = re.search(r"LAT_P99_US=([0-9.]+)", out)

        rps = float(m_rps.group(1)) if m_rps else 0.0
        tot_count = int(m_req.group(1)) if m_req else 0
        # wrk treats HTTP >= 400 as summary.errors.status (so 200 and 303 count as non-error)
        err_status = int(m_es.group(1)) if m_es else 0
        sock_errs = (
            (int(m_ec.group(1)) if m_ec else 0)
            + (int(m_er.group(1)) if m_er else 0)
            + (int(m_ew.group(1)) if m_ew else 0)
            + (int(m_et.group(1)) if m_et else 0)
        )
        errs = err_status + sock_errs
        tot_all = tot_count + sock_errs
        err_rate = (errs / tot_all * 100.0) if tot_all > 0 else 100.0

        return BenchResult(
            name=name,
            method=method,
            path=path_label,
            expected_status=expected_status,
            tool="wrk",
            rps=rps,
            p50_ms=float(m_p50.group(1)) / 1000.0 if m_p50 else 0.0,
            p95_ms=float(m_p95.group(1)) / 1000.0 if m_p95 else 0.0,
            p99_ms=float(m_p99.group(1)) / 1000.0 if m_p99 else 0.0,
            error_rate_pct=err_rate,
            total_requests=tot_all,
            errors=errs,
            note="wrk fallback (oha not installed)",
        )
    finally:
        if lua_file and lua_file.exists():
            lua_file.unlink()


def run_python_fallback_bench(
    name: str,
    method: str,
    url: str,
    path_label: str,
    headers: Dict[str, str],
    body: Optional[str],
    expected_status: int,
    duration_s: int,
    concurrency: int,
) -> BenchResult:
    opener = urllib.request.build_opener(NoRedirect())
    body_bytes = body.encode("utf-8") if body is not None else None
    deadline = time.perf_counter() + duration_s
    t_start = time.perf_counter()

    def worker() -> Tuple[List[float], int, int]:
        lats: List[float] = []
        ok = 0
        err = 0
        while time.perf_counter() < deadline:
            t0 = time.perf_counter()
            try:
                req = urllib.request.Request(url, data=body_bytes, headers=headers, method=method)
                try:
                    with opener.open(req, timeout=5) as resp:
                        _ = resp.read()
                        code = resp.status
                except urllib.error.HTTPError as e:
                    _ = e.read()
                    code = e.code
                lats.append((time.perf_counter() - t0) * 1000.0)
                if code == expected_status:
                    ok += 1
                else:
                    err += 1
            except Exception:
                err += 1
        return lats, ok, err

    all_lats: List[float] = []
    total_ok = 0
    total_err = 0
    with concurrent.futures.ThreadPoolExecutor(max_workers=concurrency) as ex:
        for lats, ok, err in ex.map(lambda _: worker(), range(concurrency)):
            all_lats.extend(lats)
            total_ok += ok
            total_err += err

    elapsed = max(0.001, time.perf_counter() - t_start)
    all_lats.sort()
    total = total_ok + total_err
    return BenchResult(
        name=name,
        method=method,
        path=path_label,
        expected_status=expected_status,
        tool="python-urllib",
        rps=total / elapsed,
        p50_ms=percentile(all_lats, 50),
        p95_ms=percentile(all_lats, 95),
        p99_ms=percentile(all_lats, 99),
        error_rate_pct=(total_err / total * 100.0) if total > 0 else 100.0,
        total_requests=total,
        errors=total_err,
        note="stdlib fallback (oha/wrk not installed)",
    )


def run_single_load_test(
    tool: str,
    name: str,
    method: str,
    url: str,
    path_label: str,
    headers: Dict[str, str],
    body: Optional[str],
    expected_status: int,
    duration_s: int,
    concurrency: int,
) -> BenchResult:
    if tool == "oha":
        return run_oha_bench(name, method, url, path_label, headers, body, expected_status, duration_s, concurrency)
    if tool == "wrk":
        return run_wrk_bench(name, method, url, path_label, headers, body, expected_status, duration_s, concurrency)
    return run_python_fallback_bench(
        name, method, url, path_label, headers, body, expected_status, duration_s, concurrency
    )


def run_asan_check(asset_version: str, js_file: str) -> Tuple[str, str]:
    tmp_dir = Path(tempfile.mkdtemp(prefix="namiflow_asan_"))
    emit_c = tmp_dir / "main.c"
    bin_path = tmp_dir / "nami-kanban-asan"
    db_path = tmp_dir / "kanban.db"
    upload_dir = tmp_dir / "uploads"
    log_path = tmp_dir / "asan.log"
    proc: Optional[subprocess.Popen[bytes]] = None
    try:
        print("[asan] Emitting C and compiling with -DNAMI_ARC_DEBUG -fsanitize=address,undefined...")
        emit_res = run_cmd(["nami", "emit-c", "main.nm"], cwd=REPO_ROOT, check=True)
        emit_c.write_text(emit_res.stdout, encoding="utf-8")
        run_cmd(
            [
                "cc",
                "-std=c11",
                "-g",
                "-O0",
                "-DNAMI_ARC_DEBUG",
                "-fsanitize=address,undefined",
                "-I",
                ".",
                str(emit_c),
                "-lsqlite3",
                "-lm",
                "-lpthread",
                "-o",
                str(bin_path),
            ],
            cwd=REPO_ROOT,
            check=True,
        )

        port = find_free_port()
        env = os.environ.copy()
        env.update(
            {
                "HOST": "127.0.0.1",
                "PORT": str(port),
                "DB_PATH": str(db_path),
                "UPLOAD_DIR": str(upload_dir),
                "APP_ENV": "development",
                "ASAN_OPTIONS": "detect_leaks=0",
            }
        )
        with log_path.open("wb") as log_f:
            proc = subprocess.Popen([str(bin_path)], cwd=str(REPO_ROOT), env=env, stdout=log_f, stderr=subprocess.STDOUT)
            base_url = f"http://127.0.0.1:{port}"
            wait_for_health(base_url, proc)
            cookie_hdr, xsrf, _session, issue_id = setup_auth_and_issue(base_url, asset_version)

            # Mixed smoke burst across all 5 paths
            opener = urllib.request.build_opener(NoRedirect())
            burst = [
                ("GET", f"{base_url}/{js_file}", {}, None),
                ("GET", f"{base_url}/board", {"Cookie": cookie_hdr}, None),
                (
                    "GET",
                    f"{base_url}/board",
                    {"Cookie": cookie_hdr, "X-Inertia": "true", "X-Inertia-Version": asset_version},
                    None,
                ),
                (
                    "GET",
                    f"{base_url}/board",
                    {
                        "Cookie": cookie_hdr,
                        "X-Inertia": "true",
                        "X-Inertia-Version": asset_version,
                        "X-Inertia-Partial-Component": "Board/Index",
                        "X-Inertia-Partial-Data": "issues",
                    },
                    None,
                ),
                (
                    "PATCH",
                    f"{base_url}/issues/{issue_id}",
                    {"Cookie": cookie_hdr, "Content-Type": "application/json", "X-XSRF-TOKEN": xsrf},
                    json.dumps({"status": "doing", "position": 0}),
                ),
            ]
            for _ in range(3):
                for method, url, hdrs, body in burst:
                    req = urllib.request.Request(
                        url,
                        data=body.encode("utf-8") if body else None,
                        headers=hdrs,
                        method=method,
                    )
                    try:
                        with opener.open(req, timeout=5) as resp:
                            _ = resp.read()
                    except urllib.error.HTTPError as e:
                        _ = e.read()

            proc.send_signal(signal.SIGTERM)
            try:
                proc.wait(timeout=5)
            except subprocess.TimeoutExpired:
                proc.kill()
                proc.wait(timeout=3)

        log_text = log_path.read_text(errors="replace") if log_path.exists() else ""
        has_asan_err = "ERROR: AddressSanitizer" in log_text or "runtime error:" in log_text
        m_arc = re.search(r"ARC_LIVE=(-?\d+)", log_text)
        arc_val = m_arc.group(1) if m_arc else "unknown"
        if has_asan_err:
            excerpt = "\n".join(log_text.splitlines()[:25])
            return "FAIL", f"ASan/UBSan error detected (`ARC_LIVE={arc_val}`).\n\n```\n{excerpt}\n```"
        if arc_val == "0":
            return "PASS", "`ARC_LIVE=0`, 0 ASan/UBSan errors across mixed 5-path smoke burst + SIGTERM."
        return "WARN", f"`ARC_LIVE={arc_val}` (no ASan/UBSan errors observed)."
    except Exception as exc:
        if proc and proc.poll() is None:
            proc.kill()
        return "FAIL", f"ASan check failed to run: `{exc}`"
    finally:
        shutil.rmtree(tmp_dir, ignore_errors=True)


def write_report(
    *,
    timestamp_utc: str,
    git_sha: str,
    tool: str,
    quick: bool,
    duration_s: int,
    concurrency: int,
    binary_bytes: int,
    public_bytes: int,
    js_file: str,
    js_bytes: int,
    js_gzip_bytes: int,
    css_files: List[Tuple[str, int, int]],
    cold_start_ms: float,
    rss_idle_kib: Optional[int],
    rss_post_kib: Optional[int],
    shutdown_clean: bool,
    results: List[BenchResult],
    asan_status: str,
    asan_detail: str,
    versions: Dict[str, str],
) -> None:
    css_summary = (
        ", ".join(
            f"`{name}` ({format_bytes(sz)}, gzip: {format_bytes(gz)})"
            for name, sz, gz in css_files
        )
        or "none"
    )
    idle_str = f"{rss_idle_kib:,} KiB ({rss_idle_kib / 1024:.2f} MiB)" if rss_idle_kib is not None else "n/a"
    post_str = f"{rss_post_kib:,} KiB ({rss_post_kib / 1024:.2f} MiB)" if rss_post_kib is not None else "n/a"
    delta_str = (
        f"{rss_post_kib - rss_idle_kib:+,} KiB ({(rss_post_kib - rss_idle_kib) / 1024:+.2f} MiB)"
        if rss_idle_kib is not None and rss_post_kib is not None
        else "n/a"
    )
    is_ci = os.environ.get("CI", "").lower() == "true"
    mode_label = "quick" if quick else "full"

    lines = [
        "# Benchmark Report — NamiFlow (`nami-inertia-kanban`)",
        "",
        f"- **Generated (UTC):** `{timestamp_utc}`",
        f"- **Git Commit:** `{git_sha}`",
        f"- **Mode:** `{mode_label}` (`duration={duration_s}s`, `concurrency={concurrency}`, load tool: `{tool}`)",
        "",
        "## Environment",
        "",
        "| Field | Value |",
        "| --- | --- |",
        f"| OS | `{platform.platform()}` |",
        f"| CPU | `{get_cpu_model()}` ({os.cpu_count() or 1} logical cores) |",
        f"| RAM | `{get_total_ram_gib():.2f} GiB` |",
        f"| `nami` | `{versions['nami']}` |",
        f"| `node` | `{versions['node']}` |",
        f"| `oha` | `{versions['oha']}` |",
        f"| `wrk` | `{versions['wrk']}` |",
        "",
        "## Artifact Size, Startup & Memory",
        "",
        "| Metric | Value |",
        "| --- | --- |",
        f"| Release binary (`nami-kanban`) | {format_bytes(binary_bytes)} |",
        f"| Total `public/` assets | {format_bytes(public_bytes)} |",
        f"| Main JS bundle (`{js_file}`) | {format_bytes(js_bytes)} (gzip: {format_bytes(js_gzip_bytes)}) |",
        f"| Tailwind CSS bundle(s) | {css_summary} |",
        f"| Cold start to `GET /health` 200 | `{cold_start_ms:.2f} ms` |",
        f"| RSS idle | `{idle_str}` |",
        f"| RSS after load | `{post_str}` |",
        f"| RSS delta | `{delta_str}` |",
        f"| Graceful `SIGTERM` shutdown | `{'PASS' if shutdown_clean else 'FAIL'}` |",
        "",
        "## Load Test Results (5 Paths)",
        "",
        "| Path | Method | Expected | RPS | p50 (ms) | p95 (ms) | p99 (ms) | Errors | Error Rate |",
        "| --- | --- | :---: | ---: | ---: | ---: | ---: | ---: | ---: |",
    ]
    for r in results:
        lines.append(
            f"| {r.name} (`{r.path}`) | `{r.method}` | `{r.expected_status}` | "
            f"{r.rps:,.1f} | {r.p50_ms:.2f} | {r.p95_ms:.2f} | {r.p99_ms:.2f} | "
            f"{r.errors}/{r.total_requests} | {r.error_rate_pct:.2f}% |"
        )

    dist_rows = [r for r in results if r.status_dist or r.error_dist]
    if dist_rows:
        lines += [
            "",
            "### Status & Error Distribution (`oha`)",
            "",
            "| Path | Status Codes | Errors |",
            "| --- | --- | --- |",
        ]
        for r in dist_rows:
            lines.append(f"| {r.name} | `{r.status_dist}` | `{r.error_dist}` |")

    lines += [
        "",
        "## Memory Safety (`--with-asan`)",
        "",
        f"- **Status:** **{asan_status}**",
        f"- {asan_detail}",
        "",
        "## Notes",
        "",
        "- Re-run locally with `python3 scripts/bench.py` (or `--quick` for fast smoke benchmarking, `--with-asan` to include ARC/ASan/UBSan verification).",
    ]
    if is_ci:
        lines.append(
            "- *Measured on a shared CI runner — expect modest jitter in RPS/p99 compared to dedicated bare-metal hardware.*"
        )
    if tool != "oha":
        lines.append(
            f"- *`oha` was not installed in this environment; load tests ran via `{tool}` fallback.*"
        )

    REPORT_PATH.parent.mkdir(parents=True, exist_ok=True)
    REPORT_PATH.write_text("\n".join(lines) + "\n", encoding="utf-8")


def main() -> int:
    parser = argparse.ArgumentParser(description="Benchmark NamiFlow (nami-inertia-kanban)")
    parser.add_argument("--quick", action="store_true", help="Short duration smoke benchmark")
    parser.add_argument("--with-asan", action="store_true", help="Run debug build with NAMI_ARC_DEBUG + ASan/UBSan")
    parser.add_argument("--skip-build", action="store_true", help="Reuse existing nami-kanban binary and public/ build")
    parser.add_argument("--duration", type=int, default=0, help="Override load test duration per path (seconds)")
    parser.add_argument("--concurrency", type=int, default=0, help="Override concurrency")
    args = parser.parse_args()

    duration_s = args.duration if args.duration > 0 else (3 if args.quick else 8)
    warmup_s = 1 if args.quick else 2
    concurrency = args.concurrency if args.concurrency > 0 else (8 if args.quick else 24)

    if shutil.which("oha"):
        tool = "oha"
    elif shutil.which("wrk"):
        tool = "wrk"
        print("[warn] `oha` not found; falling back to `wrk` (install oha for native JSON histograms).")
    else:
        tool = "python-urllib"
        print("[warn] Neither `oha` nor `wrk` found; falling back to Python stdlib HTTP loop.")

    versions = {
        "nami": first_cmd_version(["nami", "--version"]),
        "node": first_cmd_version(["node", "-v"]),
        "oha": first_cmd_version(["oha", "--version"]),
        "wrk": first_cmd_version(["wrk", "--version"]),
    }

    build_project(skip_build=args.skip_build)
    asset_version, js_file, css_files_rel = load_manifest_info()

    binary_bytes = BINARY_PATH.stat().st_size
    public_bytes = dir_size_bytes(PUBLIC_DIR)
    js_bytes = (PUBLIC_DIR / js_file).stat().st_size if (PUBLIC_DIR / js_file).exists() else 0
    js_gzip_bytes = file_gzip_bytes(PUBLIC_DIR / js_file)
    css_files = [
        (rel, (PUBLIC_DIR / rel).stat().st_size, file_gzip_bytes(PUBLIC_DIR / rel))
        for rel in css_files_rel
        if (PUBLIC_DIR / rel).exists()
    ]

    tmp_dir = Path(tempfile.mkdtemp(prefix="namiflow_bench_"))
    db_path = tmp_dir / "kanban.db"
    upload_dir = tmp_dir / "uploads"
    server_log = tmp_dir / "server.log"
    proc: Optional[subprocess.Popen[bytes]] = None
    shutdown_clean = False
    rss_idle: Optional[int] = None
    rss_post: Optional[int] = None
    cold_start_ms = 0.0
    results: List[BenchResult] = []

    try:
        port = find_free_port()
        base_url = f"http://127.0.0.1:{port}"
        env = os.environ.copy()
        env.update(
            {
                "HOST": "127.0.0.1",
                "PORT": str(port),
                "DB_PATH": str(db_path),
                "UPLOAD_DIR": str(upload_dir),
                "APP_ENV": "development",
                "APP_SECRET": "bench-secret-deterministic-for-testing-only",
            }
        )
        with server_log.open("wb") as log_f:
            proc = subprocess.Popen(
                [str(BINARY_PATH)],
                cwd=str(REPO_ROOT),
                env=env,
                stdout=log_f,
                stderr=subprocess.STDOUT,
            )
            cold_start_ms = wait_for_health(base_url, proc)
            time.sleep(0.15)
            rss_idle = get_process_rss_kib(proc.pid)
            print(f"[server] Ready in {cold_start_ms:.2f} ms (pid={proc.pid}, idle RSS={rss_idle} KiB)")

            cookie_hdr, xsrf, _session, issue_id = setup_auth_and_issue(base_url, asset_version)
            print(f"[auth] Registered bench user, seeded issue id={issue_id}, asset version={asset_version}")

            cases = [
                ("Static JS Bundle", "GET", f"/{js_file}", {}, None, 200),
                ("Board Initial HTML", "GET", "/board", {"Cookie": cookie_hdr}, None, 200),
                (
                    "Board Inertia XHR",
                    "GET",
                    "/board",
                    {"Cookie": cookie_hdr, "X-Inertia": "true", "X-Inertia-Version": asset_version},
                    None,
                    200,
                ),
                (
                    "Board Partial Reload",
                    "GET",
                    "/board",
                    {
                        "Cookie": cookie_hdr,
                        "X-Inertia": "true",
                        "X-Inertia-Version": asset_version,
                        "X-Inertia-Partial-Component": "Board/Index",
                        "X-Inertia-Partial-Data": "issues",
                    },
                    None,
                    200,
                ),
                (
                    "Issue PATCH (SQLite + CSRF)",
                    "PATCH",
                    f"/issues/{issue_id}",
                    {
                        "Cookie": cookie_hdr,
                        "Content-Type": "application/json",
                        "X-XSRF-TOKEN": xsrf,
                    },
                    json.dumps({"status": "doing", "position": 0}),
                    303,
                ),
            ]

            for name, method, path, hdrs, body, exp in cases:
                url = f"{base_url}{path}"
                # Warm-up
                _ = run_single_load_test(tool, name, method, url, path, hdrs, body, exp, warmup_s, min(4, concurrency))
                # Measure
                print(f"[bench] {name} ({method} {path}) for {duration_s}s @ c={concurrency}...")
                r = run_single_load_test(tool, name, method, url, path, hdrs, body, exp, duration_s, concurrency)
                print(
                    f"        => {r.rps:,.1f} RPS | p50={r.p50_ms:.2f}ms p95={r.p95_ms:.2f}ms "
                    f"p99={r.p99_ms:.2f}ms | err={r.error_rate_pct:.2f}% ({r.errors}/{r.total_requests})"
                )
                results.append(r)

            rss_post = get_process_rss_kib(proc.pid)
            proc.send_signal(signal.SIGTERM)
            try:
                rc = proc.wait(timeout=5)
                shutdown_clean = rc in (0, -signal.SIGTERM, 143)
            except subprocess.TimeoutExpired:
                proc.kill()
                proc.wait(timeout=3)
                shutdown_clean = False
    finally:
        if proc and proc.poll() is None:
            proc.kill()
            proc.wait(timeout=3)
        shutil.rmtree(tmp_dir, ignore_errors=True)

    if args.with_asan:
        asan_status, asan_detail = run_asan_check(asset_version, js_file)
    else:
        asan_status, asan_detail = "SKIPPED", "Run with `--with-asan` to enable ARC/ASan/UBSan verification."

    write_report(
        timestamp_utc=dt.datetime.now(dt.timezone.utc).strftime("%Y-%m-%d %H:%M:%S UTC"),
        git_sha=get_git_sha(),
        tool=tool,
        quick=args.quick,
        duration_s=duration_s,
        concurrency=concurrency,
        binary_bytes=binary_bytes,
        public_bytes=public_bytes,
        js_file=js_file,
        js_bytes=js_bytes,
        js_gzip_bytes=js_gzip_bytes,
        css_files=css_files,
        cold_start_ms=cold_start_ms,
        rss_idle_kib=rss_idle,
        rss_post_kib=rss_post,
        shutdown_clean=shutdown_clean,
        results=results,
        asan_status=asan_status,
        asan_detail=asan_detail,
        versions=versions,
    )
    print(f"[done] Report written to {REPORT_PATH}")
    return 0


if __name__ == "__main__":
    sys.exit(main())
