# NamiFlow (`nami-inertia-kanban`)

Mini Kanban / Issue Tracker built with **Nami `0.1.0` + Inertia.js v2 + React + Tailwind CSS v4 + shadcn/ui + `@dnd-kit` + SQLite3**, compiled into a **single native binary** (`~208 KB`) with no Node.js runtime in production.

## Documentation

- [`docs/spec.md`](./docs/spec.md) — Feature & protocol specification
- [`docs/plan.md`](./docs/plan.md) — Phased implementation plan
- [`AGENTS.md`](./AGENTS.md) — Agent & contributor architecture/security rules
- [`DESIGN.md`](./DESIGN.md) — Visual design system (*Modern SaaS hangat*: stone + blue + emerald, light default + dark mode toggle)

## Prerequisites

- Nami compiler `0.1.0` (`nami`)
- C11 compiler (`cc`) and SQLite3 dev headers (`libsqlite3-dev` on Ubuntu/Debian, `sqlite` on macOS)
- Node.js + npm (for building the frontend bundle only)

## Build & Run

```bash
# 1. Build frontend assets into ./public
cd frontend && npm install && npm run build && cd ..

# 2. Build single native Nami binary
nami build --release main.nm -I . -o nami-kanban

# 3. Run (optional --seed seeds demo@namiflow.dev / demo1234 when DB is empty in development)
APP_ENV=development ./nami-kanban --seed
```

Open [http://127.0.0.1:8080](http://127.0.0.1:8080).

### Rapid Frontend Dev

```bash
# Terminal 1: backend
APP_ENV=development ./nami-kanban --seed

# Terminal 2: Vite dev server (proxies backend routes to 127.0.0.1:8080)
cd frontend && npm run dev
```

## Security Notes (Demo v1)

- **Sessions:** Signed `nami_session` cookie (`HttpOnly; SameSite=Lax`, plus `Secure` when `APP_ENV=production`).
- **CSRF:** Double-submit `XSRF-TOKEN` cookie matched against `X-XSRF-TOKEN` via `timingSafeEqual`.
- **Passwords:** Per-user random salt + iterated `hmacSha256` with `APP_SECRET` pepper, verified via `timingSafeEqual`. For high-scale production, swap this in `db.h`/`auth.nm` for Argon2id via `extern "C"`.
- **Uploads:** Limited to `2 MiB`, extension/MIME allowlist (`.png`, `.jpg`, `.jpeg`, `.webp`, `.pdf`, `.txt`), stored under random hex filenames and checked against `user_id` ownership on download.
- **Static & Upload Safety:** All paths pass through `safePath`, and binary responses use `http.bytes`.

## Benchmarks

Run the automated benchmark locally (writes `docs/BENCHMARK.md`):

```bash
# Quick smoke benchmark (3s per path)
python3 scripts/bench.py --quick

# Full benchmark + ARC/ASan/UBSan check
python3 scripts/bench.py --with-asan
```

Uses `oha` if installed, falling back to `wrk` or a Python stdlib HTTP loop. In GitHub Actions, trigger **Benchmark NamiFlow Kanban** manually via `workflow_dispatch` (inputs: `commit_report` default `false`, `run_asan` default `true`); `docs/BENCHMARK.md` is always uploaded as a workflow artifact.
