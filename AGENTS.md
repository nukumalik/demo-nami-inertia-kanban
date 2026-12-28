# AGENTS.md — NamiFlow (`nami-inertia-kanban`)

Panduan wajib untuk AI agent dan kontributor saat membangun, memodifikasi, dan memverifikasi **NamiFlow** (mini Kanban / Issue Tracker berbasis Nami `0.1.0` + Inertia.js v2 + React + Tailwind CSS v4 + shadcn/ui + SQLite3).

---

## 1. Snapshot Proyek & Stack

- **Nama:** `nami-inertia-kanban` (brand UI: **NamiFlow**)
- **Bahasa Backend:** Nami `0.1.0` (compiled to ISO C11, single native binary) — `nami.toml` memakai `edition = "2027"`, `entry = "main.nm"`
- **Database:** SQLite3 (`3.46.1`, `libsqlite3-dev` terpasang) melalui C FFI lokal (`./db.h`)
- **Frontend:** Vite + React + TypeScript + `@inertiajs/react` **v2** + Tailwind CSS v4 (`@tailwindcss/vite`) + shadcn/ui + `lucide-react` + `sonner` + `@dnd-kit/core` (`@dnd-kit/sortable`, `@dnd-kit/utilities`)
- **Runtime Produksi:** Single native binary tanpa Node.js; aset frontend di-build ke `public/` dan disajikan oleh server Nami (`static.nm`)
- **Dokumen Sumber:**
  - Spesifikasi: [`docs/spec.md`](./docs/spec.md)
  - Rencana implementasi: [`docs/plan.md`](./docs/plan.md)
  - Sistem desain visual: [`DESIGN.md`](./DESIGN.md)

---

## 2. Koreksi Penting Terhadap `docs/spec.md`

- **C Interop Syntax:** `docs/spec.md` menyebut `import c`. Sintaks asli Nami `0.1.0` adalah `extern "C"`:
  ```nami
  extern "C" {
    header: "./db.h"
    link: "sqlite3"

    function nami_db_open(path: string): int
  }
  ```
  Selalu ikuti pola ini (referensi resmi: `nami-lang/examples/rest-api/main.nm` dan `db.h`).
- **Versi Inertia:** Frontend menggunakan `@inertiajs/react` **v2** (protokol dasar `X-Inertia`, `409` + `X-Inertia-Location`, `303` redirect, dan partial reload tetap mengikuti kontrak `inertia.nm`).
- **Drag & Drop:** Menggunakan `@dnd-kit/core` (+ `@dnd-kit/sortable` & `@dnd-kit/utilities`) untuk drag antar dan dalam kolom, dengan fallback `DropdownMenu` pada setiap kartu untuk aksesibilitas keyboard/mobile.
- **Persistence Reorder:** Tetap gunakan `PATCH /issues/:id` (`{ status?, position? }`). Re-indexing `position` pada kolom sumber/tujuan dilakukan secara atomik dalam transaksi SQLite (`BEGIN IMMEDIATE ... COMMIT`) di `db.h`.
- **Theming:** Default **light mode** (palet neutral `stone`, aksen biru & emerald) dengan tombol toggle `.dark` di navbar yang tersimpan di `localStorage`.
- **Seed Data:** Opsional via flag `--seed` (atau auto-seed 1 user demo + contoh kartu hanya ketika `APP_ENV=development` dan database masih kosong).

---

## 3. Struktur Direktori Target

```text
nami-inertia-kanban/
├── AGENTS.md
├── DESIGN.md
├── nami.toml
├── main.nm          # Entry point, CLI flag (--seed), env config, route dispatch, graceful shutdown
├── types.nm         # Struct bersama: PublicUser, Issue, Flash, Filters, Counts, PageProps
├── db.h             # Helper C untuk SQLite3 (schema, prepared statements, transaksi reorder)
├── db.nm            # Binding extern "C" ke ./db.h + helper seed data
├── auth.nm          # Password hashing, signed session cookie, CSRF double-submit
├── inertia.nm       # Adapter Inertia (manifest version, 409, HTML escape, JSON XHR, partial reload)
├── static.nm        # Static asset & upload serving (safePath + MIME + http.bytes)
├── docs/
│   ├── spec.md
│   └── plan.md
├── data/            # Runtime SQLite & uploads (WAJIB masuk .gitignore)
│   ├── kanban.db
│   └── uploads/
├── frontend/        # Vite + React + Inertia v2 + Tailwind v4 + shadcn/ui + dnd-kit
│   ├── package.json
│   ├── tsconfig.json
│   ├── vite.config.ts
│   ├── components.json
│   └── src/
│       ├── main.tsx
│       ├── app.css
│       ├── lib/utils.ts
│       ├── components/ui/
│       ├── components/Layout.tsx
│       ├── components/IssueCard.tsx
│       └── Pages/
│           ├── Auth/Login.tsx
│           ├── Auth/Register.tsx
│           └── Board/Index.tsx
└── public/          # Hasil `vite build` (.vite/manifest.json + assets/)
```

---

## 4. Aturan Arsitektur & Konvensi Kode

### Backend (Nami `0.1.0` & `db.h`)
- **Satu tanggung jawab per file:** Jangan menumpuk logika SQL, Inertia, atau static file di `main.nm`.
- **Prepared statements wajib:** Semua query SQL di `db.h` wajib memakai `sqlite3_prepare_v2` + `sqlite3_bind_*`. Dilarang merangkai input user ke string SQL.
- **Kepemilikan data:** Setiap query `SELECT`/`PATCH`/`DELETE` issue maupun `GET /uploads/:file` wajib memfilter `user_id` dari sesi terverifikasi.
- **Transaksi reorder:** Saat `PATCH /issues/:id` mengubah `status` atau `position`, jalankan `BEGIN IMMEDIATE` → geser/re-index `position` kolom terdampak → `COMMIT` (atau `ROLLBACK` jika gagal).
- **Manajemen memori:** Pastikan semua buffer sementara di `db.h` tidak bocor, dan seluruh alokasi Nami bersih saat diuji dengan `-DNAMI_ARC_DEBUG -fsanitize=address,undefined` (`ARC_LIVE=0`).
- **Primitif stdlib yang digunakan:**
  - `std/http`: `serveWithOptions`, `html`, `json`, `bytes`, `redirect(303)`, `status`, `rawHeaders`, `setCookies`, `safePath`, `parseQuery`, `parseForm`, `parseCookies`, `formatCookie`, `signCookie`, `verifyCookie`, `parseMultipart`.
  - `std/crypto`: `sha256`, `hmacSha256`, `randomHex`, `timingSafeEqual`.
  - `std/json`: `decode<T>`, `encode`.
- **Flash message:** Kirim via cookie flash bertanda tangan atau state one-shot yang otomatis dibersihkan setelah dibaca pada request `GET` berikutnya agar muncul tepat satu kali di `Sonner`.

### Keamanan (Non-Negotiable)
- **Session Cookie (`nami_session`):** Ditandatangani dengan `signCookie` / `verifyCookie` memakai `APP_SECRET`. Wajib `HttpOnly; SameSite=Lax; Path=/; Max-Age=604800` (tambahkan `Secure` jika `APP_ENV == "production"`).
- **CSRF (`XSRF-TOKEN`):** Double-submit cookie (`HttpOnly=false; SameSite=Lax; Path=/`). Semua `POST`/`PATCH`/`DELETE` wajib mencocokkan cookie `XSRF-TOKEN` dengan header `X-XSRF-TOKEN` menggunakan `timingSafeEqual`; tolak dengan `403` jika tidak cocok atau kosong.
- **Password Hash:** Format `<salt_hex>$<hmac_sha256_hex>` dengan `randomHex(16)` per user dan iterasi `hmacSha256` memakai pepper `APP_SECRET`, diverifikasi via `timingSafeEqual`.
- **Uploads (`parseMultipart`):** Batas maksimal **2 MiB** per file. Allowlist ekstensi & MIME: `.png`, `.jpg`, `.jpeg`, `.webp`, `.pdf`, `.txt`. Nama file di disk selalu acak (`randomHex(16) + ext`), jangan pernah memakai `filename` mentah dari klien.
- **Path Traversal:** Semua path `/assets/*` dan `/uploads/:file` wajib melewati `safePath` sebelum `fs.read`. Sajikan file biner dengan `http.bytes(200, mime, data)`.
- **HTML Attribute Escaping:** Saat menyisipkan JSON ke `<div id="app" data-page='...'>`, escape `&`, `"`, `'`, `<`, dan `>`.
- **APP_SECRET:** Di mode `production`, wajib gagal startup (`exit(1)`) bila `APP_SECRET` kosong.

### Frontend (React + TypeScript + Inertia v2)
- Gunakan alias `@/` untuk `./src/`.
- Pakai token CSS dari `src/app.css` (lihat `DESIGN.md`); hindari warna hex acak di komponen.
- Gunakan `router.visit` / `router.post` / `router.patch` / `router.delete` / `useForm` dari `@inertiajs/react`.
- **Drag & Drop Optimistic Update:** Perbarui posisi lokal saat `onDragEnd` agar terasa instan, lalu kirim `PATCH /issues/:id` dengan `preserveScroll: true`; jika gagal, kembalikan state dari props server terbaru.
- Pastikan semua kontrol ikon punya `aria-label` dan aksi move/edit/delete juga bisa dijangkau tanpa drag-and-drop.

---

## 5. Perintah Penting

```bash
# Build frontend (menghasilkan public/.vite/manifest.json & public/assets/*)
cd frontend && npm install && npm run build && cd ..

# Dev server frontend (proxy ke backend Nami di 127.0.0.1:8080)
cd frontend && npm run dev

# Cek & test Nami
nami check main.nm
nami test main.nm

# Build binary rilis
nami build --release main.nm -o nami-kanban

# Jalankan (opsional dengan seed demo di development)
APP_ENV=development ./nami-kanban --seed
```

---

## 6. Checklist Verifikasi Sebelum Selesai

1. `nami check main.nm` dan `nami test main.nm` lulus tanpa error.
2. `cd frontend && npm run build` sukses dan menghasilkan `public/.vite/manifest.json`.
3. Register, login, logout, dan CSRF (`403` saat token hilang/salah) terverifikasi.
4. Drag-and-drop antar/dalam kolom serta reload halaman mempertahankan urutan (`position`) dan `status` di SQLite.
5. Upload & preview attachment PNG/JPG utuh byte-for-byte; path traversal (`/assets/../main.nm`, `/uploads/%2e%2e/kanban.db`) ditolak `400`/`404`.
6. Build debug dengan `-DNAMI_ARC_DEBUG -fsanitize=address,undefined` lulus dengan **`ARC_LIVE=0`**.
7. `SIGINT`/`SIGTERM` menutup server secara graceful.
