# Spec: NamiFlow — Mini Kanban / Issue Tracker (Nami `v0.1.0` + Inertia.js + React + Tailwind CSS + shadcn/ui + SQLite)

Official showcase demo proving that **Nami `v0.1.0`** is ready to build modern Laravel/Rails-style web applications (Inertia.js + React + Tailwind CSS + shadcn/ui + SQLite) compiled into a **single native binary** with no Node.js runtime in production.

## 1. Goals & Non-Goals

### Goals

- Demonstrate all `v0.1.0` web primitives working together in a real-world app:
  - `std/http`: `serveWithOptions`, `html`, `json`, `bytes`, `redirect(303)`, `rawHeaders`, `setCookies`, `safePath`, `parseQuery`, `parseForm`, `parseCookies`, `formatCookie`, `signCookie`, `verifyCookie`, `parseMultipart`.
  - `std/crypto`: `sha256`, `hmacSha256`, `randomHex`, `timingSafeEqual`.
  - `std/json`: `decode<T>` & `encode`.
  - `import c`: native SQLite3 without a heavy ORM.
- Deliver a modern SPA-like UX (no full page reloads, drag-and-drop/column movement, flash notifications, image attachment uploads) with a clean, accessible UI built on **Tailwind CSS + shadcn/ui**.
- Single-binary deployment: frontend assets produced by `vite build` (including purged Tailwind CSS) are served directly by the Nami server (`http.bytes` + `http.safePath`).

### Non-Goals (Demo v1 Scope)

- No Inertia SSR (Server-Side Rendering) — strictly CSR.
- No WebSockets or real-time multi-user sync.
- No multi-tenancy or complex RBAC (simple per-user authentication only).
- No email verification or password reset flow.

## 2. Architecture & Folder Structure

```text
examples/nami-inertia-kanban/
├── nami.toml                  # Package manifest (edition = "2026" / "2027")
├── main.nm                    # Entry point, route dispatch, server startup
├── inertia.nm                 # Reusable Inertia.js protocol adapter (v1)
├── auth.nm                    # Signed cookie session, password hash, CSRF check
├── db.nm                      # SQLite3 wrapper (via import c) & schema migration
├── static.nm                  # Static asset serving (Vite manifest + MIME + safePath)
├── types.nm                   # Shared structs (User, Issue, Flash, PageProps)
├── data/                      # Runtime directory (gitignored)
│   ├── kanban.db
│   └── uploads/
├── frontend/                  # Vite + React + @inertiajs/react + Tailwind CSS + shadcn/ui
│   ├── package.json
│   ├── tsconfig.json          # Path alias "@/*" -> "./src/*"
│   ├── vite.config.ts         # @tailwindcss/vite + alias "@"
│   ├── components.json        # shadcn/ui config (baseColor, cssVariables, aliases)
│   └── src/
│       ├── main.tsx           # createInertiaApp entry
│       ├── app.css            # @import "tailwindcss"; + shadcn/ui theme CSS variables
│       ├── lib/
│       │   └── utils.ts       # cn() helper (clsx + tailwind-merge)
│       ├── components/
│       │   ├── ui/            # shadcn/ui components (button, card, badge, dialog, input, textarea, select, label, dropdown-menu, sonner, separator, skeleton)
│       │   ├── Layout.tsx     # Navbar, Toaster (sonner) for flash props, logout button
│       │   └── IssueCard.tsx  # Kanban card + priority badge + move menu + attachment preview
│       └── Pages/
│           ├── Auth/Login.tsx
│           ├── Auth/Register.tsx
│           └── Board/Index.tsx # 3-column Kanban board + create/edit Dialog + filter bar
└── public/                    # Output of `vite build` (manifest.json + assets/)
```

### Frontend UI Stack (Tailwind CSS + shadcn/ui)

- **Tailwind CSS v4 (`tailwindcss` + `@tailwindcss/vite`)**: Integrated directly through the Vite plugin with no separate `tailwind.config.js`; `@import "tailwindcss";` in `src/app.css` automatically tree-shakes unused utility classes during `vite build`.
- **shadcn/ui (Radix UI + `class-variance-authority` + `clsx` + `tailwind-merge` + `lucide-react`)**: Copied directly into `src/components/ui/` for easy customization and static bundling by Vite.
- **`vite.config.ts` configuration:**
  - Enable `@tailwindcss/vite` and `@vitejs/plugin-react` plugins.
  - Define `resolve.alias: { "@": path.resolve(__dirname, "./src") }`.
  - Set `build.manifest: true` and `build.outDir: "../public"` so `inertia.nm` can read `public/.vite/manifest.json`.
- **Page-to-Component Mapping:**
  - `Auth/Login` & `Auth/Register`: `Card`, `Label`, `Input`, `Button`, inline error text using the `text-destructive` token.
  - `Layout`: sticky Tailwind header, account/logout `DropdownMenu`, and `Sonner` (`Toaster`) that automatically triggers a toast when `props.flash` changes.
  - `Board/Index`: responsive 3-column grid (`grid-cols-1 md:grid-cols-3 gap-4`), search filter (`Input`) & status filter (`Select`), create/edit modal (`Dialog` + `Textarea`), and `IssueCard` (`Card`, priority `Badge`, `DropdownMenu` for moving columns/deleting).
- **Theming & Dark Mode:** CSS variables `:root` / `.dark` in `src/app.css` (standard shadcn/ui), allowing optional dark mode by toggling the `.dark` class on `<html>`.

### Request Flow

```mermaid
flowchart LR
    B["Browser (React + Inertia + shadcn/ui)"] -->|"GET/POST + X-Inertia + Cookie"| N["Nami HTTP Server (epoll/kqueue)"]
    N --> S{"Path /assets/* or /uploads/*?"}
    S -- "Yes" --> ST["static.nm (safePath + http.bytes)"]
    S -- "No" --> A["auth.nm (verifyCookie + CSRF)"]
    A --> R["main.nm Route Handler"]
    R --> DB["db.nm (SQLite3)"]
    R --> IN["inertia.nm (HTML initial / JSON XHR / 409 / 303)"]
    IN --> B
```

## 3. SQLite Database Schema (`db.nm`)

```sql
CREATE TABLE IF NOT EXISTS users (
  id INTEGER PRIMARY KEY AUTOINCREMENT,
  email TEXT NOT NULL UNIQUE,
  name TEXT NOT NULL,
  password_hash TEXT NOT NULL,   -- format: <salt_hex>$<hmac_sha256_hex>
  created_at INTEGER NOT NULL
);

CREATE TABLE IF NOT EXISTS issues (
  id INTEGER PRIMARY KEY AUTOINCREMENT,
  user_id INTEGER NOT NULL REFERENCES users(id) ON DELETE CASCADE,
  title TEXT NOT NULL,
  description TEXT NOT NULL DEFAULT '',
  status TEXT NOT NULL CHECK(status IN ('todo', 'doing', 'done')) DEFAULT 'todo',
  priority TEXT NOT NULL CHECK(priority IN ('low', 'medium', 'high')) DEFAULT 'medium',
  position INTEGER NOT NULL DEFAULT 0,
  attachment_name TEXT,          -- original filename (display)
  attachment_path TEXT,          -- safe filename on disk (randomHex.ext)
  created_at INTEGER NOT NULL,
  updated_at INTEGER NOT NULL
);

CREATE INDEX IF NOT EXISTS idx_issues_user_status ON issues(user_id, status, position);
```

_(Note: for a portable demo without external Argon2/bcrypt dependencies, use a per-user random salt `crypto.randomHex(16)` + iterated `crypto.hmacSha256` with a pepper from `APP_SECRET`, verified via `crypto.timingSafeEqual`. Document in the README that high-scale production deployments can swap this out for Argon2id via `import c`.)_

## 4. Inertia Adapter Contract (`inertia.nm`)

### Headers & Protocol

1. **Asset Version:** Short SHA-256 digest of `public/.vite/manifest.json` computed at startup (fallback to startup timestamp in dev mode).
2. **Version Mismatch (`409`):** If `req.method == "GET"`, header `x-inertia == "true"`, and `x-inertia-version != currentVersion`:
   - Return status `409` with `rawHeaders: [{ name: "X-Inertia-Location", value: fullUrl }]`.
3. **Initial Visit (no `x-inertia: true`):**
   - Return `http.html(200, htmlTemplate)` embedding `<div id="app" data-page='...'></div>` (JSON escaped for `&`, `"`, `'`, `<`, `>`).
   - Include `<script type="module">` and `<link rel="stylesheet">` tags resolved from `manifest.json`.
4. **Inertia XHR Visit (`x-inertia: true`):**
   - Return `http.json(200, pageJson)` with `rawHeaders`:
     - `X-Inertia: true`
     - `Vary: X-Inertia`
5. **Mutation Redirects:** All successful `POST`, `PUT`, `PATCH`, and `DELETE` requests must return `http.redirect(303, targetPath)`.
6. **Partial Reloads:** If `x-inertia-partial-component == component` and `x-inertia-partial-data` is present, filter top-level `props` keys to the requested CSV list.

### Shared Props (included on every page)

```typescript
type Flash = {
  kind: string     // "success" | "error"
  message: string
}

type PublicUser = {
  id!: int
  name: string
  email: string
}

type SharedProps = {
  auth?: PublicUser
  flash?: Flash
  csrfToken: string
}
```

## 5. Route Table & Data Contracts

| Method   | Path             | Auth     | Input                                                          | Response / Action                                                                                      |
| -------- | ---------------- | -------- | -------------------------------------------------------------- | ------------------------------------------------------------------------------------------------------ |
| `GET`    | `/`              | Optional | —                                                              | Redirect `303` to `/board` if authenticated, or `/login` otherwise                                     |
| `GET`    | `/login`         | Guest    | —                                                              | Inertia page `Auth/Login`                                                                              |
| `POST`   | `/login`         | Guest    | Form/JSON `{ email, password }`                                | Verify credentials → set `nami_session` + `XSRF-TOKEN` cookies → `303 /board`                          |
| `GET`    | `/register`      | Guest    | —                                                              | Inertia page `Auth/Register`                                                                           |
| `POST`   | `/register`      | Guest    | Form/JSON `{ name, email, password }`                          | Insert user → auto-login → `303 /board`                                                                |
| `POST`   | `/logout`        | Auth     | CSRF                                                           | Clear cookies (`Max-Age=0`) → `303 /login`                                                             |
| `GET`    | `/board`         | Auth     | Query `?status=&q=`                                            | Inertia page `Board/Index` (`issues`, `filters`, `counts`)                                             |
| `POST`   | `/issues`        | Auth     | JSON / `multipart/form-data`                                   | Validate, save optional attachment, insert issue → `303 /board`                                        |
| `PATCH`  | `/issues/:id`    | Auth     | JSON `{ title?, description?, priority?, status?, position? }` | Update row owned by `user_id` → `303 /board`                                                           |
| `DELETE` | `/issues/:id`    | Auth     | CSRF                                                           | Delete issue & associated attachment file → `303 /board`                                               |
| `GET`    | `/uploads/:file` | Auth     | —                                                              | `http.safePath` + DB ownership check → `http.bytes(200, mime, data)`                                   |
| `GET`    | `/assets/*`      | Public   | —                                                              | `http.safePath` → `http.bytes(200, mime, data)` + `Cache-Control: public, max-age=31536000, immutable` |

_(Note: `:id` and `:file` route parameters can be matched cleanly in `main.nm` using `string.startsWith` + `string.slice` / `regex.match`.)_

## 6. Security & Cookie Strategy (`auth.nm` & `static.nm`)

- **Signed Session Cookie (`nami_session`):**
  - Payload: `<user_id>:<expires_unix_ms>:<nonce_hex>`
  - Signed with `http.signCookie(payload, appSecret)` and verified with `http.verifyCookie(token, appSecret)` (constant-time).
  - Attributes: `HttpOnly; SameSite=Lax; Path=/; Max-Age=604800` (append `Secure` when `APP_ENV == "production"`).
- **CSRF Protection (`XSRF-TOKEN`):**
  - Double-submit cookie: server sets `XSRF-TOKEN` (`httpOnly: false`, `SameSite=Lax`, `Path=/`) containing `crypto.randomHex(32)`.
  - Axios / `@inertiajs/react` automatically reads the `XSRF-TOKEN` cookie and echoes it in the `X-XSRF-TOKEN` header.
  - On all `POST`/`PATCH`/`DELETE` requests, the server compares the cookie and header using `crypto.timingSafeEqual`. Reject with `403` on mismatch.
- **Attachment Uploads (`http.parseMultipart`):**
  - File size limit: max `2 MiB` per file (validated before writing to disk).
  - Extension & MIME allowlist: `.png`, `.jpg`, `.jpeg`, `.webp`, `.pdf`, `.txt`.
  - Stored filename is always randomly generated (`crypto.randomHex(16) + ext`) — **never** use the raw client `filename`.
- **Static Asset & Upload Safety:**
  - Always pass paths through `http.safePath(rawPath)` before `fs.read` (rejects `%2e%2e`, `\`, null bytes, and `..`).
  - Serve with `http.bytes(200, mime, data)` so binary files (images/fonts) are never truncated by `\0`.

## 7. Configuration & Run Commands

### Environment Variables

| Variable     | Default                                              | Purpose                                            |
| ------------ | ---------------------------------------------------- | -------------------------------------------------- |
| `HOST`       | `127.0.0.1`                                          | HTTP server bind address                           |
| `PORT`       | `8080`                                               | HTTP server port                                   |
| `APP_SECRET` | _(required in prod; random dev fallback at startup)_ | HMAC secret for `signCookie` & password hashing    |
| `DB_PATH`    | `./data/kanban.db`                                   | SQLite database file path                          |
| `UPLOAD_DIR` | `./data/uploads`                                     | Attachment storage directory                       |
| `APP_ENV`    | `development`                                        | Set to `production` to enable `Secure` cookie flag |

### Initial Frontend Setup (Tailwind CSS + shadcn/ui)

```bash
cd frontend
npm install tailwindcss @tailwindcss/vite lucide-react
npx shadcn@latest init
npx shadcn@latest add button card badge dialog input textarea select label dropdown-menu sonner separator skeleton
cd ..
```

### Build & Run

```bash
# 1. Build frontend (React + Inertia + Tailwind CSS + shadcn/ui)
cd frontend && npm install && npm run build && cd ..

# 2. Build & run single native Nami binary
nami build --release main.nm -o nami-kanban
./nami-kanban
```

_(For rapid frontend development, run `npm run dev` inside `frontend/` with a Vite proxy to `http://127.0.0.1:8080` for all non-asset routes.)_

## 8. Acceptance Checklist (Definition of Done)

- [ ] Register, login, and logout work with `nami_session` (`HttpOnly`, signed) + `XSRF-TOKEN` (`timingSafeEqual`).
- [ ] `POST`/`PATCH`/`DELETE` requests with a missing or invalid `X-XSRF-TOKEN` are rejected with **`403`**.
- [ ] Navigation across pages (`/login` ↔ `/register` ↔ `/board`) happens via XHR (`X-Inertia: true`) without full page reloads.
- [ ] Asset version mismatch on `GET` returns **`409`** with the `X-Inertia-Location` header.
- [ ] Create, filter (`?status=&q=`), column move (`PATCH`), and delete issue operations persist in SQLite.
- [ ] All pages render cleanly using Tailwind CSS v4 + shadcn/ui components (including `Dialog`, `Select`, `Badge`, `DropdownMenu`, and `Sonner` toast for `flash` props), with the built stylesheet loaded from `public/.vite/manifest.json`.
- [ ] PNG/JPG attachment upload and preview remain byte-for-byte intact via `parseMultipart` + `http.bytes`.
- [ ] Path traversal attempts (`/assets/../main.nm`, `/uploads/%2e%2e/kanban.db`) are rejected with **`400`/`404`** by `http.safePath`.
- [ ] Binary passes `-DNAMI_ARC_DEBUG -fsanitize=address,undefined` with **`ARC_LIVE=0`**.
- [ ] `SIGINT`/`SIGTERM` shuts down the server gracefully without dropping active responses.
