# Implementation Plan — NamiFlow (`nami-inertia-kanban`)

Rencana implementasi bertahap untuk membangun **NamiFlow** sesuai [`docs/spec.md`](./spec.md), keputusan interview `/grill-me`, [`AGENTS.md`](../AGENTS.md), dan [`DESIGN.md`](../DESIGN.md).

---

## Keputusan Kunci yang Dikunci

| Topik | Keputusan |
| --- | --- |
| **SQLite3** | `libsqlite3-dev` (`3.46.1`) sudah terpasang. Gunakan `extern "C" { header: "./db.h" link: "sqlite3" }` (bukan `import c`). |
| **Drag & Drop** | `@dnd-kit/core` + `@dnd-kit/sortable` + `@dnd-kit/utilities` (antar & dalam kolom) + fallback `DropdownMenu`. |
| **Reorder API** | Tetap pakai `PATCH /issues/:id` (`{ status?, position? }`) dengan transaksi SQLite re-index atomik di `db.h`. |
| **Frontend Stack** | `@inertiajs/react` **v2**, React, Vite, Tailwind CSS v4 (`@tailwindcss/vite`), shadcn/ui, `lucide-react`, `sonner`. |
| **Tema Visual** | Modern SaaS hangat (`stone` + aksen `blue` & `emerald`), **default light mode** + toggle `.dark` di `localStorage`. |
| **Seed Data** | Opsional via flag `--seed` (atau auto-seed 1 akun demo + contoh kartu hanya saat `APP_ENV=development` & DB kosong). |

---

## Fase 1 — Fondasi Konfigurasi & Data Layer (`db.h`, `db.nm`, `types.nm`)

1. **Perbarui `.gitignore`:**
   - Tambahkan `data/`, `public/`, `frontend/node_modules/`, `frontend/dist/`, `nami-kanban`.
2. **Buat `types.nm`:**
   - Definisikan struct bersama: `PublicUser`, `Issue`, `Flash`, `Filters`, `Counts`, `BoardPageProps`, `AuthPageProps`.
3. **Buat `db.h` (C helper SQLite3):**
   - `nami_db_open(path)` — buka SQLite, aktifkan `PRAGMA foreign_keys = ON;` dan `PRAGMA journal_mode = WAL;`, jalankan migrasi tabel `users`, `issues`, dan index `idx_issues_user_status`.
   - `nami_db_close()` — tutup koneksi saat graceful shutdown.
   - User ops: `nami_db_create_user`, `nami_db_find_user_by_email_json`, `nami_db_find_user_by_id_json`, `nami_db_user_count`.
   - Issue ops: `nami_db_list_issues_json(user_id, status_filter, query_filter)`, `nami_db_counts_json(user_id)`, `nami_db_create_issue(...)`, `nami_db_get_issue_attachment(issue_id, user_id)`, `nami_db_find_attachment_owner(attachment_path)`, `nami_db_delete_issue(issue_id, user_id)`.
   - **Reorder & Update Atomik (`nami_db_update_and_reorder_issue`):**
     - Buka `BEGIN IMMEDIATE`.
     - Ambil `status` & `position` lama milik `(id, user_id)`.
     - Update field opsional (`title`, `description`, `priority`).
     - Jika `status` atau `position` berubah:
       - Rapikan urutan kolom asal (jika pindah kolom) dan sisipkan issue di `position` target (di-clamp ke `[0, len]`), lalu re-index berurutan `0, 1, 2, ...`.
     - `COMMIT` (atau `ROLLBACK` bila ada error).
   - Pastikan semua query memakai prepared statement (`sqlite3_prepare_v2` + `sqlite3_bind_*`) dan JSON escaping aman di C helper (tangani `"`, `\`, newline, tab, control chars `< 0x20`).
4. **Buat `db.nm`:**
   - Binding `extern "C" { header: "./db.h" link: "sqlite3" ... }`.
   - Helper seed data (`seedDemoIfNeeded`) untuk `--seed` atau DB kosong saat `APP_ENV == "development"`.

**Exit Criteria Fase 1:** `nami check` + unit test ringan `db.nm` (`open` → `create user` → `create issues` → `reorder` → `filter` → `delete`) lulus dengan `libsqlite3-dev`.

---

## Fase 2 — Keamanan, Session, CSRF & Static Serving (`auth.nm`, `static.nm`)

1. **Buat `auth.nm`:**
   - `hashPassword(password, appSecret)` → `<salt_hex>$<iterated_hmac_sha256_hex>` menggunakan `randomHex(16)` + iterasi `hmacSha256`.
   - `verifyPassword(password, storedHash, appSecret)` → verifikasi dengan `timingSafeEqual`.
   - `createSessionCookie(userId, appSecret, isProd)` → payload `<user_id>:<expires_unix_ms>:<nonce_hex>`, ditandatangani `signCookie`, atribut `HttpOnly; SameSite=Lax; Path=/; Max-Age=604800` (+ `Secure` bila `isProd`).
   - `getAuthenticatedUser(req, appSecret)` → parse cookie `nami_session`, `verifyCookie`, cek expiry, lookup `PublicUser` dari DB.
   - `createCsrfToken()` & `createCsrfCookie(token, isProd)` → `XSRF-TOKEN` (`HttpOnly=false; SameSite=Lax; Path=/`).
   - `verifyCsrf(req)` → cocokkan cookie `XSRF-TOKEN` vs header `X-XSRF-TOKEN` via `timingSafeEqual`.
   - Flash cookie helper (`setFlashCookie` / `consumeFlashCookie`) agar pesan sukses/error bertahan melewati redirect `303` lalu hilang setelah 1× render.
2. **Buat `static.nm`:**
   - Resolver MIME lengkap (`.js`, `.mjs`, `.css`, `.svg`, `.png`, `.jpg`, `.jpeg`, `.webp`, `.pdf`, `.txt`, `.woff2`, `.json`, `.ico`).
   - `serveAsset(relPath)` → validasi `safePath`, baca biner dari `public/assets/`, kembalikan `http.bytes(200, mime, data)` dengan header `Cache-Control: public, max-age=31536000, immutable`.
   - `serveUpload(uploadDir, fileName, userId)` → validasi `safePath`, cek kepemilikan file di DB (`user_id`), kembalikan `http.bytes(200, mime, data)` + `X-Content-Type-Options: nosniff`.
   - `saveAttachment(uploadDir, part)` → validasi ukuran `<= 2 MiB`, allowlist ekstensi & MIME (`.png`, `.jpg`, `.jpeg`, `.webp`, `.pdf`, `.txt`), simpan sebagai `randomHex(16) + ext`.

**Exit Criteria Fase 2:** Unit test hash/verify password, sign/verify session cookie, CSRF mismatch, dan `safePath` traversal lulus.

---

## Fase 3 — Adapter Inertia & Routing Server (`inertia.nm`, `main.nm`)

1. **Buat `inertia.nm`:**
   - Baca `public/.vite/manifest.json` saat startup; hitung short `sha256` sebagai `assetVersion` (fallback timestamp startup jika manifest belum ada).
   - Helper `escapeHtmlAttr(str)` untuk `&`, `"`, `'`, `<`, `>`.
   - `inertiaRender(req, component, props, url, manifest, version)`:
     - Jika `req.method == "GET"` && header `x-inertia == "true"` && `x-inertia-version != version` → kembalikan `409` dengan `X-Inertia-Location: <url>`.
     - Partial reload: jika `x-inertia-partial-component == component` dan `x-inertia-partial-data` ada, filter top-level `props` ke CSV keys tersebut (tetap sertakan prop yang diminta).
     - Jika `x-inertia == "true"` → `http.json(200, pageJson)` dengan header `X-Inertia: true` dan `Vary: X-Inertia`.
     - Initial visit → `http.html(200, htmlShell)` dengan:
       - Inline anti-flash dark mode script membaca `localStorage.getItem("namiflow-theme")`.
       - Tag `<link rel="stylesheet">` dan `<script type="module">` dari manifest Vite.
       - `<div id="app" data-page='...'></div>`.
   - Helper `inertiaRedirect(path, setCookies)` → `redirect(303, path)`.
2. **Implementasi `main.nm`:**
   - Baca env vars: `HOST` (`127.0.0.1`), `PORT` (`8080`), `APP_SECRET` (wajib di `production`, random fallback di `development`), `DB_PATH` (`./data/kanban.db`), `UPLOAD_DIR` (`./data/uploads`), `APP_ENV` (`development`).
   - Pastikan direktori `data/` dan `data/uploads/` ada.
   - Parse flag `--seed` via `std/cli`.
   - Route table lengkap sesuai `docs/spec.md`:
     - `GET /` → `303 /board` atau `303 /login`
     - `GET /login`, `POST /login`
     - `GET /register`, `POST /register`
     - `POST /logout` (CSRF wajib)
     - `GET /board` (`?status=&q=`)
     - `POST /issues` (JSON / `multipart/form-data`, CSRF wajib)
     - `PATCH /issues/:id` (JSON `{ title?, description?, priority?, status?, position? }`, CSRF wajib, transaksi reorder)
     - `DELETE /issues/:id` (CSRF wajib, hapus row + file attachment di disk bila ada)
     - `GET /uploads/:file` (Auth + ownership check + `safePath`)
     - `GET /assets/*` (Public + `safePath` + immutable cache)
   - Graceful shutdown pada `SIGINT` / `SIGTERM` + `nami_db_close()`.

**Exit Criteria Fase 3:** Backend lolos `nami check`, `nami test`, dan build `nami build --release main.nm -o nami-kanban`.

---

## Fase 4 — Setup Frontend & Design System (`frontend/`)

1. Inisialisasi proyek Vite + React + TypeScript di `frontend/`.
2. Install dependencies:
   - Core: `@inertiajs/react` (v2), `axios`, `lucide-react`, `sonner`
   - Styling: `tailwindcss`, `@tailwindcss/vite`, `clsx`, `tailwind-merge`, `class-variance-authority`
   - DnD: `@dnd-kit/core`, `@dnd-kit/sortable`, `@dnd-kit/utilities`
3. Inisialisasi shadcn/ui (`components.json`, `src/lib/utils.ts`) dan tambahkan komponen:
   - `button`, `card`, `badge`, `dialog`, `input`, `textarea`, `select`, `label`, `dropdown-menu`, `sonner`, `separator`, `skeleton`.
4. Konfigurasi `frontend/vite.config.ts`:
   - Plugin `@vitejs/plugin-react` dan `@tailwindcss/vite`.
   - Alias `"@": path.resolve(__dirname, "./src")`.
   - `build: { manifest: true, outDir: "../public", emptyOutDir: true }`.
   - `server.proxy` mengarah ke `http://127.0.0.1:8080` untuk semua route backend selama `npm run dev`.
5. Implementasi token warna **stone + blue + emerald** (`:root` default light + `.dark`) di `frontend/src/app.css` sesuai [`DESIGN.md`](../DESIGN.md).
6. Implementasi `frontend/src/main.tsx` dengan `createInertiaApp` dan `import.meta.glob("./Pages/**/*.tsx", { eager: true })`.

**Exit Criteria Fase 4:** `cd frontend && npm run build` berhasil tanpa warning/error TS dan menghasilkan `public/.vite/manifest.json`.

---

## Fase 5 — Halaman Auth, Layout & Board Kanban

1. **`components/Layout.tsx`:**
   - Sticky navbar hangat (`NamiFlow` logo, tombol toggle tema `.dark` tersimpan di `localStorage`, `DropdownMenu` akun + `Logout`).
   - `<Toaster />` (`sonner`) yang otomatis memicu toast saat `props.flash` baru datang.
2. **`Pages/Auth/Login.tsx` & `Pages/Auth/Register.tsx`:**
   - Centered card sesuai `DESIGN.md`, `useForm` dari `@inertiajs/react`, inline error `text-destructive`, tautan pindah antar halaman via `<Link>`.
3. **`components/IssueCard.tsx`:**
   - Integrasi `useSortable` dari `@dnd-kit/sortable`.
   - Drag handle (`GripVertical`), judul, deskripsi (`line-clamp-2`), badge prioritas, preview attachment (thumbnail gambar / chip dokumen), timestamp ringkas.
   - `DropdownMenu` untuk **Edit**, **Move to Todo/Doing/Done**, dan **Delete**.
4. **`Pages/Board/Index.tsx`:**
   - Header ringkas (counter `total`, `todo`, `doing`, `done`) + tombol **"+ New Issue"**.
   - Filter bar (`Input` search `?q=` dengan debounce, `Select` filter status `?status=`, tombol reset filter) yang memicu `router.get("/board", ..., { preserveState: true, preserveScroll: true, replace: true })`.
   - `DndContext` (`PointerSensor` + `KeyboardSensor`) + `DragOverlay` + 3 `SortableContext` kolom (`todo`, `doing`, `done`).
   - Optimistic state update saat `onDragEnd`, lalu `router.patch(\`/issues/${id}\`, { status, position }, { preserveScroll: true })` (rollback ke props server bila gagal).
   - `Dialog` Create/Edit dengan dukungan upload file attachment (limit `2 MiB`, `forceFormData: true`).
   - Empty state dashed per kolom.

**Exit Criteria Fase 5:** Seluruh flow CRUD, drag-and-drop reorder, filter, auth, flash toast, dark mode toggle, dan attachment upload berjalan mulus end-to-end.

---

## Fase 6 — Verifikasi, Keamanan & Memory Audit

Jalankan checklist penuh dari `docs/spec.md` dan `AGENTS.md`:

1. **Smoke & Auth:** Register → auto-login → `/board` → logout → login ulang → pastikan `nami_session` `HttpOnly` dan `XSRF-TOKEN` terpasang.
2. **CSRF:** Kirim `POST`/`PATCH`/`DELETE` tanpa / dengan `X-XSRF-TOKEN` salah → pastikan **`403`**.
3. **Inertia Protocol:**
   - Navigasi `/login` ↔ `/register` ↔ `/board` memakai XHR (`X-Inertia: true`).
   - `GET /board` dengan `X-Inertia: true` dan `X-Inertia-Version: stale` → **`409`** + header `X-Inertia-Location`.
4. **Kanban & SQLite Persistence:**
   - Create, edit, filter (`?status=&q=`), drag antar/dalam kolom, reload halaman → urutan & status konsisten.
   - Delete issue → baris dan file attachment terhapus.
5. **Upload & Path Traversal:**
   - Upload PNG/JPG ≤ 2 MiB → unduh ulang via `/uploads/:file` dan bandingkan checksum (`sha256sum`) agar byte-for-byte identik.
   - Uji `/assets/../main.nm` dan `/uploads/%2e%2e/kanban.db` → ditolak **`400`/`404`**.
6. **Memory Safety:** Compile dengan `-DNAMI_ARC_DEBUG -fsanitize=address,undefined`, jalankan smoke test request, hentikan dengan `SIGINT`/`SIGTERM`, dan pastikan **`ARC_LIVE=0`**.
7. **Dokumentasi:** Update `README.md` dengan instruksi build/run dan catatan keamanan demo.
