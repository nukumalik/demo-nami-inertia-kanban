# Benchmark Report — NamiFlow (`nami-inertia-kanban`)

- **Generated (UTC):** `2026-12-28 07:09:37 UTC`
- **Git Commit:** `uncommitted`
- **Mode:** `quick` (`duration=3s`, `concurrency=8`, load tool: `wrk`)

## Environment

| Field | Value |
| --- | --- |
| OS | `Linux-6.18.33.2-microsoft-standard-WSL2-x86_64-with-glibc2.43` |
| CPU | `11th Gen Intel(R) Core(TM) i7-1185G7 @ 3.00GHz` (4 logical cores) |
| RAM | `7.76 GiB` |
| `nami` | `nami 0.1.0` |
| `node` | `v24.21.0` |
| `oha` | `not installed` |
| `wrk` | `wrk debian/4.1.0-4build3 [epoll] Copyright (C) 2012 Will Glozer` |

## Artifact Size, Startup & Memory

| Metric | Value |
| --- | --- |
| Release binary (`nami-kanban`) | 212.21 KiB (217,304 B) |
| Total `public/` assets | 770.36 KiB (788,851 B) |
| Main JS bundle (`assets/main-CgmRX45A.js`) | 737.08 KiB (754,774 B) |
| Tailwind CSS bundle(s) | `assets/main-vV3poXTy.css` (33.10 KiB (33,891 B)) |
| Cold start to `GET /health` 200 | `34.29 ms` |
| RSS idle | `4,756 KiB (4.64 MiB)` |
| RSS after load | `5,692 KiB (5.56 MiB)` |
| RSS delta | `+936 KiB (+0.91 MiB)` |
| Graceful `SIGTERM` shutdown | `PASS` |

## Load Test Results (5 Paths)

| Path | Method | Expected | RPS | p50 (ms) | p95 (ms) | p99 (ms) | Errors | Error Rate |
| --- | --- | :---: | ---: | ---: | ---: | ---: | ---: | ---: |
| Static JS Bundle (`/assets/main-CgmRX45A.js`) | `GET` | `200` | 252.6 | 26.98 | 56.93 | 64.87 | 0/762 | 0.00% |
| Board Initial HTML (`/board`) | `GET` | `200` | 3,150.4 | 2.23 | 5.23 | 10.41 | 0/9469 | 0.00% |
| Board Inertia XHR (`/board`) | `GET` | `200` | 7,858.5 | 0.92 | 2.86 | 10.00 | 0/23677 | 0.00% |
| Board Partial Reload (`/board`) | `GET` | `200` | 8,148.1 | 0.90 | 2.13 | 7.90 | 0/25257 | 0.00% |
| Issue PATCH (SQLite + CSRF) (`/issues/7`) | `PATCH` | `303` | 7,464.0 | 0.98 | 2.00 | 3.47 | 8/22409 | 0.04% |

## Memory Safety (`--with-asan`)

- **Status:** **PASS**
- `ARC_LIVE=0`, 0 ASan/UBSan errors across mixed 5-path smoke burst + SIGTERM.

## Notes

- Re-run locally with `python3 scripts/bench.py` (or `--quick` for fast smoke benchmarking, `--with-asan` to include ARC/ASan/UBSan verification).
- *`oha` was not installed in this environment; load tests ran via `wrk` fallback.*
