# Benchmark Report — NamiFlow (`nami-inertia-kanban`)

- **Generated (UTC):** `2026-12-28 07:31:35 UTC`
- **Git Commit:** `20860f0`
- **Mode:** `quick` (`duration=3s`, `concurrency=8`, load tool: `wrk`)

## Environment

| Field | Value |
| --- | --- |
| OS | `Linux-7.0.0-1024-azure-x86_64-with-glibc2.43` |
| CPU | `AMD EPYC 7763 64-Core Processor` (4 logical cores) |
| RAM | `15.61 GiB` |
| `nami` | `nami 0.1.0` |
| `node` | `v22.24.0` |
| `oha` | `oha 1.17.0` |
| `wrk` | `not installed` |

## Artifact Size, Startup & Memory

| Metric | Value |
| --- | --- |
| Release binary (`nami-kanban`) | 216.52 KiB (221,720 B) |
| Total `public/` assets | 768.19 KiB (786,623 B) |
| Main JS bundle (`assets/main-DF37hmk7.js`) | 330.28 KiB (338,202 B) (gzip: 105.40 KiB (107,930 B)) |
| Tailwind CSS bundle(s) | `assets/main-vV3poXTy.css` (33.10 KiB (33,891 B), gzip: 6.79 KiB (6,949 B)) |
| Cold start to `GET /health` 200 | `28.85 ms` |
| RSS idle | `4,760 KiB (4.65 MiB)` |
| RSS after load | `5,240 KiB (5.12 MiB)` |
| RSS delta | `+480 KiB (+0.47 MiB)` |
| Graceful `SIGTERM` shutdown | `PASS` |

## Load Test Results (5 Paths)

| Path | Method | Expected | RPS | p50 (ms) | p95 (ms) | p99 (ms) | Errors | Error Rate |
| --- | --- | :---: | ---: | ---: | ---: | ---: | ---: | ---: |
| Static JS Bundle (`/assets/main-DF37hmk7.js`) | `GET` | `200` | 813.6 | 9.06 | 18.91 | 22.99 | 0/2446 | 0.00% |
| Board Initial HTML (`/board`) | `GET` | `200` | 12,868.8 | 0.58 | 0.99 | 1.22 | 0/39894 | 0.00% |
| Board Inertia XHR (`/board`) | `GET` | `200` | 9,717.0 | 0.78 | 1.41 | 2.08 | 0/30116 | 0.00% |
| Board Partial Reload (`/board`) | `GET` | `200` | 3,758.7 | 1.46 | 8.94 | 15.59 | 0/11337 | 0.00% |
| Issue PATCH (SQLite + CSRF) (`/issues/7`) | `PATCH` | `303` | 6,652.4 | 1.00 | 5.04 | 13.69 | 0/20021 | 0.00% |

## Memory Safety (`--with-asan`)

- **Status:** **PASS**
- `ARC_LIVE=0`, 0 ASan/UBSan errors across mixed 5-path smoke burst + SIGTERM.

## Notes

- Re-run locally with `python3 scripts/bench.py` (or `--quick` for fast smoke benchmarking, `--with-asan` to include ARC/ASan/UBSan verification).
- *Measured on a shared CI runner — expect modest jitter in RPS/p99 compared to dedicated bare-metal hardware.*
