# DESIGN.md — NamiFlow Design System

Panduan desain visual dan interaksi untuk **NamiFlow** (mini Kanban / Issue Tracker).

- **Arah Estetika:** *Modern SaaS hangat* — bersih, taktil, tenang, dan mudah dipindai dalam waktu lama.
- **Palet Dasar:** Neutral **stone** (hangat, bukan abu-abu dingin) dengan aksen **blue** (aksi utama / fokus) dan **emerald** (selesai / sukses).
- **Mode Warna:** Default **Light mode**, dengan dukungan **Dark mode** penuh melalui class `.dark` pada `<html>` yang di-toggle dari navbar dan disimpan di `localStorage` (`key: "namiflow-theme"`).
- **Implementasi:** Tailwind CSS v4 (`@import "tailwindcss";` + `@custom-variant dark (&:where(.dark, .dark *));`) dan variabel CSS shadcn/ui di `frontend/src/app.css`.

---

## 1. Prinsip Desain

1. **Kejelasan di atas dekorasi:** Kolom Kanban adalah bintang utama; chrome header dan filter dibuat ringkas agar area papan luas.
2. **Hierarki hangat & kontras sehat:** Latar kanvas `stone-50`, permukaan kolom `stone-100`, dan kartu `white` menciptakan kedalaman halus tanpa bayangan berat.
3. **Sinyal warna konsisten:** Biru hanya untuk aksi utama/fokus/kolom aktif, emerald untuk status selesai & sukses, amber untuk prioritas sedang, dan rose/red hanya untuk prioritas tinggi & aksi destruktif.
4. **Ramah keyboard & mouse:** Drag-and-drop (`@dnd-kit`) terasa ringan dan responsif, tetapi setiap kartu tetap menyediakan `DropdownMenu` untuk pindah kolom, edit, dan hapus.

---

## 2. Token Warna (CSS Variables)

Gunakan token semantik shadcn/ui di seluruh komponen (hindari menaruh hex mentah langsung di JSX).

### Light Mode (`:root` — Default)

| Token | Nilai | Penggunaan |
| --- | --- | --- |
| `--background` | `#fafaf9` (`stone-50`) | Kanvas halaman utama |
| `--foreground` | `#1c1917` (`stone-900`) | Teks utama & judul |
| `--card` | `#ffffff` | Kartu isu, card Auth, dialog |
| `--card-foreground` | `#1c1917` (`stone-900`) | Teks dalam kartu |
| `--popover` | `#ffffff` | DropdownMenu & Select popover |
| `--popover-foreground` | `#1c1917` (`stone-900`) | Teks popover |
| `--primary` | `#2563eb` (`blue-600`) | Tombol utama, link aktif, ring fokus |
| `--primary-foreground` | `#ffffff` | Teks di atas tombol utama |
| `--secondary` | `#f5f5f4` (`stone-100`) | Permukaan kolom Kanban, tombol sekunder |
| `--secondary-foreground` | `#292524` (`stone-800`) | Teks sekunder tegas |
| `--muted` | `#f5f5f4` (`stone-100`) | Latar chip netral, skeleton |
| `--muted-foreground` | `#78716c` (`stone-500`) | Label, timestamp, placeholder |
| `--accent` | `#eff6ff` (`blue-50`) | Hover halus / dropzone aktif |
| `--accent-foreground` | `#1d4ed8` (`blue-700`) | Teks di atas `--accent` |
| `--destructive` | `#dc2626` (`red-600`) | Hapus, validasi error |
| `--destructive-foreground` | `#ffffff` | Teks tombol destruktif |
| `--border` | `#e7e5e4` (`stone-200`) | Border kartu, input, separator |
| `--input` | `#d6d3d1` (`stone-300`) | Garis input form |
| `--ring` | `#3b82f6` (`blue-500`) | Focus ring |
| `--radius` | `0.625rem` (`10px`) | Radius default kartu & kontrol |

### Dark Mode (`.dark`)

| Token | Nilai | Penggunaan |
| --- | --- | --- |
| `--background` | `#141210` | Kanvas hangat gelap |
| `--foreground` | `#fafaf9` (`stone-50`) | Teks utama |
| `--card` | `#1c1917` (`stone-900`) | Kartu isu, card Auth, dialog |
| `--card-foreground` | `#fafaf9` (`stone-50`) | Teks dalam kartu |
| `--popover` | `#1c1917` (`stone-900`) | DropdownMenu & Select |
| `--popover-foreground` | `#fafaf9` (`stone-50`) | Teks popover |
| `--primary` | `#3b82f6` (`blue-500`) | Aksi utama |
| `--primary-foreground` | `#0c1425` | Teks tombol utama kontras tinggi |
| `--secondary` | `#292524` (`stone-800`) | Permukaan kolom Kanban |
| `--secondary-foreground` | `#f5f5f4` (`stone-100`) | Teks sekunder |
| `--muted` | `#292524` (`stone-800`) | Skeleton & chip netral |
| `--muted-foreground` | `#a8a29e` (`stone-400`) | Label & teks bantu |
| `--accent` | `#172554` (`blue-950`) | Highlight hover / dropzone aktif |
| `--accent-foreground` | `#93c5fd` (`blue-300`) | Teks aksen |
| `--destructive` | `#ef4444` (`red-500`) | Error & hapus |
| `--destructive-foreground` | `#ffffff` | Teks tombol destruktif |
| `--border` | `#36322f` | Border hangat halus |
| `--input` | `#44403c` (`stone-700`) | Garis input |
| `--ring` | `#60a5fa` (`blue-400`) | Focus ring |

### Warna Semantik Tambahan (Status Kolom & Prioritas)

| Kategori | Token / Kelas Light | Kelas Dark | Keterangan |
| --- | --- | --- | --- |
| Status **Todo** | Dot `bg-stone-400` | `dark:bg-stone-500` | Netral hangat |
| Status **Doing** | Dot `bg-blue-500` | `dark:bg-blue-400` | Sedang dikerjakan |
| Status **Done** | Dot `bg-emerald-500` | `dark:bg-emerald-400` | Selesai (`--success`) |
| Prioritas **Low** | `bg-stone-100 text-stone-700 border-stone-200` | `dark:bg-stone-800 dark:text-stone-300 dark:border-stone-700` | Tenang |
| Prioritas **Medium** | `bg-amber-50 text-amber-800 border-amber-200` | `dark:bg-amber-950/60 dark:text-amber-300 dark:border-amber-800` | Perlu perhatian |
| Prioritas **High** | `bg-rose-50 text-rose-700 border-rose-200` | `dark:bg-rose-950/60 dark:text-rose-300 dark:border-rose-800` | Mendesak |
| Toast **Success** | `emerald-600` accent icon/border | `emerald-400` | Flash `kind: "success"` |
| Toast **Error** | `destructive` (`red-600`) | `red-400` | Flash `kind: "error"` |

---

## 3. Tipografi & Skala

- **Font UI:** `Inter`, `ui-sans-serif`, `system-ui`, sans-serif (fallback bersih bila offline tanpa CDN font).
- **Font Angka / Kode:** `font-variant-numeric: tabular-nums` untuk counter kolom (`Todo 4`, `Doing 2`, `Done 7`).

| Elemen | Ukuran / Weight | Kelas Tailwind |
| --- | --- | --- |
| Brand Wordmark | 16px / SemiBold | `text-base font-semibold tracking-tight` |
| Judul Halaman | 24px / SemiBold | `text-2xl font-semibold tracking-tight` |
| Judul Kolom Kanban | 14px / SemiBold | `text-sm font-semibold` |
| Judul Kartu Isu | 14px / Medium | `text-sm font-medium leading-snug` |
| Deskripsi Kartu | 12.5px / Regular | `text-[13px] text-muted-foreground line-clamp-2` |
| Badge & Meta | 11–12px / Medium | `text-xs font-medium` |

---

## 4. Layout & Spacing

- **Container Utama:** `max-w-7xl mx-auto px-4 sm:px-6 lg:px-8`
- **Navbar (`Layout.tsx`):**
  - Sticky `top-0 z-30 h-14 border-b border-border/80 bg-background/85 backdrop-blur`.
  - Kiri: Logo mark `NamiFlow` (kotak kecil rounded-md warna `primary` + ikon grid/kanban).
  - Kanan: Tombol **Toggle Tema** (`Sun` / `Moon` icon button), serta `DropdownMenu` akun (nama, email, tombol **Logout**).
- **Header Board & Filter Bar (`Board/Index.tsx`):**
  - Baris atas: judul "My Board", ringkasan angka total/aktif/selesai, dan tombol primary **"+ New Issue"**.
  - Filter bar: `Input` pencarian (`?q=`) dengan debounce ~250ms, `Select` filter status (`All` / `Todo` / `Doing` / `Done`), dan tombol clear filter bila aktif.
- **Grid Kanban 3 Kolom:**
  - Responsif: `grid grid-cols-1 md:grid-cols-3 gap-4 items-start`.
  - Setiap kolom: `rounded-xl bg-secondary/70 border border-border/70 p-3 min-h-[260px]` dengan header berisi dot status, label kolom, dan badge count (`tabular-nums`).
  - Saat drag hover (`isOver`): ring biru tipis `ring-2 ring-primary/40 bg-accent/50` agar target drop sangat jelas.
- **Empty State Kolom:**
  - Kotak dashed halus `border border-dashed border-border rounded-lg p-6 text-center text-xs text-muted-foreground` dengan pesan singkat ("No issues here yet — drag a card or create one").

---

## 5. Komponen Utama

### `IssueCard.tsx`
- Wadah: `bg-card border border-border rounded-[var(--radius)] p-3.5 shadow-[0_1px_2px_rgba(28,25,23,0.04)] hover:border-stone-300 dark:hover:border-stone-600 transition-colors`.
- Baris atas: drag handle (`GripVertical`, muncul tegas saat hover / fokus), judul isu, dan tombol `...` (`DropdownMenu` berisi **Edit**, **Move to Todo/Doing/Done**, separator, **Delete**).
- Deskripsi: opsional, maksimal 2 baris (`line-clamp-2`).
- Attachment:
  - Jika gambar (`.png`, `.jpg`, `.jpeg`, `.webp`): thumbnail kecil `h-24 w-full object-cover rounded-md border border-border/60` yang mengarah ke `/uploads/:file`.
  - Jika `.pdf` / `.txt`: chip kecil dengan ikon `Paperclip` + nama asli file (`attachment_name`, terpotong rapi dengan `truncate`).
- Footer kartu: `Badge` prioritas (kiri) + tanggal relatif/ringkas (kanan).
- **State Dragging:**
  - Placeholder di kolom asal: `opacity-40 ring-1 ring-primary/30`.
  - `DragOverlay`: kartu utuh terangkat `shadow-lg rotate-[1.5deg] scale-[1.02] cursor-grabbing`.

### Dialog Create / Edit Issue
- Memakai shadcn/ui `Dialog` (`max-w-md`).
- Field berurutan: **Title** (required), **Description** (`Textarea`), **Status** & **Priority** (2 kolom sejajar `Select`), **Attachment** (file input dengan catatan limit `Max 2 MiB · PNG, JPG, WEBP, PDF, TXT` dan preview nama file).
- Validasi error tampil inline memakai `text-xs text-destructive`.
- Footer: `Cancel` (variant `ghost` / `outline`) dan `Save Issue` / `Create Issue` (variant `default`).

### Halaman Auth (`Login` & `Register`)
- Centered vertical layout pada kanvas `stone-50` dengan aksen gradien radial biru/emerald sangat tipis di latar atas.
- `Card` `w-full max-w-sm shadow-sm`, wordmark `NamiFlow`, judul + subjudul singkat, form dengan `Label`, `Input`, `Button` full-width, error inline `text-destructive`, dan tautan pindah antar `/login` ↔ `/register`.

### Notifikasi (`Sonner`)
- `<Toaster position="bottom-right" richColors closeButton />` di `Layout.tsx`.
- Memantau `props.flash`; jika ada `{ kind, message }`, memicu `toast.success(message)` atau `toast.error(message)`.
- Hindari duplikasi toast pada render ulang dengan menyimpan key unik flash terakhir.

---

## 6. Motion & Aksesibilitas

- **Transisi:** Cepat dan tenang (`150ms–200ms ease-out`) untuk hover, ring dropzone, dan transisi dialog.
- **Reduced Motion:** Hormati preferensi `prefers-reduced-motion: reduce` (kurangi rotasi/scale pada `DragOverlay`).
- **Kontras:** Minimal WCAG AA (4.5:1 untuk teks biasa, termasuk teks muted di atas `stone-50` dan `stone-900`).
- **Keyboard:** `@dnd-kit` dilengkapi `KeyboardSensor` + `sortableKeyboardCoordinates`, ditambah fallback penuh via `DropdownMenu` pada setiap kartu.
- **Theme Init Anti-Flash:** Pasang inline script kecil di template HTML `inertia.nm` untuk membaca `localStorage.getItem("namiflow-theme")` dan menerapkan class `.dark` sebelum React di-mount.
