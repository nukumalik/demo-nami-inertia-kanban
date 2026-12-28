# Benchmark Report — NamiFlow (`nami-inertia-kanban`)

- **Generated (UTC):** `2026-12-28 07:26:30 UTC`
- **Git Commit:** `20860f0`
- **Mode:** `full` (`duration=8s`, `concurrency=24`, load tool: `oha`)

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
| Release binary (`nami-kanban`) | 204.15 KiB (209,048 B) |
| Total `public/` assets | 770.36 KiB (788,851 B) |
| Main JS bundle (`assets/main-CgmRX45A.js`) | 737.08 KiB (754,774 B) |
| Tailwind CSS bundle(s) | `assets/main-vV3poXTy.css` (33.10 KiB (33,891 B)) |
| Cold start to `GET /health` 200 | `29.98 ms` |
| RSS idle | `4,208 KiB (4.11 MiB)` |
| RSS after load | `5,212 KiB (5.09 MiB)` |
| RSS delta | `+1,004 KiB (+0.98 MiB)` |
| Graceful `SIGTERM` shutdown | `PASS` |

## Load Test Results (5 Paths)

| Path | Method | Expected | RPS | p50 (ms) | p95 (ms) | p99 (ms) | Errors | Error Rate |
| --- | --- | :---: | ---: | ---: | ---: | ---: | ---: | ---: |
| Static JS Bundle (`/assets/main-CgmRX45A.js`) | `GET` | `200` | 3,820.0 | 5.83 | 7.33 | 12.95 | 1/30548 | 0.00% |
| Board Initial HTML (`/board`) | `GET` | `200` | 2,942.7 | 7.86 | 9.79 | 16.01 | 1/23522 | 0.00% |
| Board Inertia XHR (`/board`) | `GET` | `200` | 9,145.5 | 2.60 | 3.19 | 5.31 | 1/73159 | 0.00% |
| Board Partial Reload (`/board`) | `GET` | `200` | 9,373.0 | 2.29 | 3.15 | 5.38 | 1/74979 | 0.00% |
| Issue PATCH (SQLite + CSRF) (`/issues/7`) | `PATCH` | `303` | 4,269.3 | 5.30 | 7.77 | 11.19 | 1/34139 | 0.00% |

## Memory Safety (`--with-asan`)

- **Status:** **PASS**
- `ARC_LIVE=0`, 0 ASan/UBSan errors across mixed 5-path smoke burst + SIGTERM.

## Notes

- Re-run locally with `python3 scripts/bench.py` (or `--quick` for fast smoke benchmarking, `--with-asan` to include ARC/ASan/UBSan verification).
- *Measured on a shared CI runner — expect modest jitter in RPS/p99 compared to dedicated bare-metal hardware.*
