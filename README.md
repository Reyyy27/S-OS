# S-OS (Simple Operating System)

S-OS adalah sistem operasi mini berbasis **xv6 (x86, bahasa C)** yang berjalan di **QEMU**.
Proyek ini dibuat untuk Tugas Besar Sistem Operasi: kernel nyata (bukan simulasi di atas
Linux/Windows) dengan shell internal, logo ASCII saat booting, dan demonstrasi konsep OS:
proses/thread, penjadwalan preemptive, sinkronisasi, deadlock, alokator memori, sistem
berkas, dan proteksi.

> Status dokumen: sebagian fitur di bawah **masih rencana**. Kolom Status menunjukkan
> yang sudah dikerjakan. Centang `[x]` saat fitur selesai dan lolos uji.

---

## 1. Basis kode dan lisensi

- Basis: [xv6-public](https://github.com/mit-pdos/xv6-public) (MIT, versi x86).
  Lisensi asli ada di berkas `LICENSE`; berkas itu tidak boleh dihapus.
- Bagian bawaan xv6 yang kami pakai tanpa perubahan: bootloader, scheduler Round Robin,
  `spinlock`/`sleeplock`, `kalloc`, filesystem, paging, dan shell `sh`.
- Bagian buatan kelompok dicatat di `STRUKTUR_FILE.md` (berkas baru dan berkas yang diubah).
- Penggunaan AI dan kode pihak ketiga dicatat di bagian 9 dan menjadi Lampiran 3 laporan.

---

## 2. Fitur dan status (8 ketentuan minimum)

| # | Ketentuan | Implementasi di S-OS | Perintah demo | Status |
|---|---|---|---|---|
| 1 | Boot dan CLI | Bootloader xv6, logo ASCII, menu boot, shell `sh` dengan prompt `SOS>` dan perintah buatan | `about`, `help`, `meminfo`, `ps` | `[ ]` logo dan menu ada; perintah buatan belum |
| 2 | Proses dan thread | Tabel proses xv6 dengan status dipetakan ke New/Ready/Running/Waiting/Terminated | `ps`, `tasks` | `[ ]` |
| 3 | Scheduler preemptive | Round Robin xv6 (timer interrupt memanggil `yield`, `swtch` memindah konteks); counter pergantian per proses | `ps` (kolom SWITCH), `tasks` | `[ ]` |
| 4 | Sinkronisasi | Mutex kernel (`sleep`/`wakeup`) dan counter bersama; bandingkan tanpa dan dengan mutex | `race nosync`, `race sync` | `[~]` kode ditambahkan; uji runtime pending |
| 5 | Deadlock | Dua proses, dua mutex, urutan berlawanan; lalu versi pencegahan (urutan sama) | `deadlock demo`, `deadlock fix` | `[~]` kode ditambahkan; uji runtime pending |
| 6 | Alokator memori | `kalloc`/`kfree` xv6 dengan statistik total/terpakai/tersedia dan uji Out of Memory | `meminfo`, `memtest`, `memtest oom` | `[ ]` |
| 7 | VFS (CRUD) | Filesystem xv6 (berbasis disk image); demo Create, Read, Update, Delete berkas teks | `fsdemo`, `cat`, `echo`, `rm`, `ls` | `[ ]` |
| 8 | Proteksi | Pemisahan user mode dan kernel mode; akses ke memori kernel diblokir | `prot` | `[ ]` |

Catatan keputusan yang perlu dikonfirmasi ke dosen:

- Filesystem xv6 berbasis disk image (`fs.img`), bukan RAMDisk murni. Ketentuan 7 menyebut
  "RAMDisk atau mekanisme setara".
- xv6 tidak punya thread dalam satu proses. "Thread" di S-OS diwujudkan sebagai proses
  kernel-scheduled yang berbagi counter lewat syscall. Jika diminta thread sungguhan,
  tambahkan `clone` (lihat bagian Pengembangan lanjut di `STRUKTUR_FILE.md`).

---

## 3. Prasyarat

Ubuntu atau WSL (Ubuntu):

```bash
sudo apt update
sudo apt install build-essential gcc-multilib qemu-system-x86
```

## 4. Build dan menjalankan

```bash
make clean
make
make qemu-nox          # tanpa jendela, I/O di terminal
# atau
make qemu              # dengan jendela QEMU, input serial di terminal
```

Untuk demo scheduler yang mudah dibaca, jalankan dengan satu CPU:

```bash
make qemu-nox CPUS=1
```

Keluar dari QEMU: tekan `Ctrl+A`, lepas, lalu `X`.

Jika `make` gagal karena versi GCC baru, catat pesan error-nya dan sesuaikan flag di
`Makefile` (bagian `CFLAGS`), lalu tulis perubahannya di `STRUKTUR_FILE.md`.

---

## 5. Cara memakai

Saat booting muncul logo S-OS dan menu:

```
  1. Start shell
  2. System information
  3. Command help
```

Pilih `1` untuk membuka shell `SOS>`. Daftar perintah buatan kelompok (target):

| Perintah | Fungsi |
|---|---|
| `help` | Daftar perintah |
| `about` | Nama S-OS, versi, dan anggota kelompok |
| `ps` | Tabel proses: PID, nama, status (New/Ready/Running/Waiting/Terminated), jumlah pergantian |
| `tasks` | Menjalankan dua tugas berbeda sekaligus lalu menampilkan statusnya |
| `race nosync` / `race sync` | Demo race condition tanpa dan dengan mutex |
| `deadlock demo` / `deadlock fix` | Demo deadlock dan pencegahannya |
| `meminfo` | Memori total, terpakai, dan tersedia |
| `memtest` / `memtest oom` | Alokasi dan pelepasan memori; uji Out of Memory |
| `fsdemo` | Demo CRUD berkas teks |
| `prot` | Demo proteksi: akses sah berhasil, akses ke memori kernel ditolak |

Perintah bawaan xv6 yang masih bisa dipakai: `ls`, `cat`, `echo`, `rm`, `mkdir`, `grep`,
`wc`, `kill`, `ln`.

---

## 6. Panduan demo (untuk penilaian)

Contoh keluaran di bawah adalah **rencana**; sesuaikan dengan hasil nyata dan jadikan
tangkapan layar untuk Bab III laporan.

| ID | Skenario | Langkah | Hasil yang diharapkan |
|---|---|---|---|
| T1 | Boot dan CLI | `make qemu-nox`, pilih `1`, ketik `help`, `about`, `ps` | Logo tampil, prompt `SOS>`, 3 perintah buatan berjalan |
| T2 | Proses dan status | `tasks`, lalu `ps` | Dua proses berbeda; status berubah antara READY, RUNNING, WAITING, TERMINATED |
| T3 | Preemption | `tasks`, lalu `ps` dua kali | Kolom SWITCH bertambah untuk kedua proses tanpa proses memanggil yield |
| T4 | Race condition | `race nosync`, lalu `race sync` | nosync: hasil kurang dari nilai target; sync: tepat sama dengan target |
| T5 | Deadlock | `deadlock demo`, lalu `deadlock fix` | demo: kedua proses WAITING selamanya (terlihat di `ps`); fix: keduanya selesai |
| T6 | Alokator memori | `meminfo`, `memtest`, `meminfo` | Terpakai naik saat alokasi dan kembali setelah pelepasan |
| T7 | Out of Memory | `memtest oom`, lalu `meminfo`, `ls` | Pesan alokasi gagal; kernel dan shell tetap hidup |
| T8 | CRUD berkas | `fsdemo` | Buat, baca, ubah, hapus berkas berurutan; berkas hilang setelah hapus |
| T9 | Proteksi | `prot` | Akses sah berhasil; akses ke alamat kernel ditolak (proses dihentikan, kernel aman) |

Setiap uji dijalankan minimal dua kali.

---

## 7. Struktur proyek

Lihat `STRUKTUR_FILE.md` untuk pohon folder, daftar berkas baru/diubah, daftar syscall baru,
dan penjelasan flow tiap fitur.

```
boot/      bootloader dan startup assembly
kernel/    kernel (proses, memori, filesystem, trap, syscall)
include/   header kernel dan user
user/      init, shell, dan program/perintah pengguna
tools/     mkfs dan generator
build/     hasil build (diabaikan git)
```

---

## 8. Tim dan pembagian tugas

| Anggota | Nama | Modul |
|---|---|---|
| A | (isi nama) | Boot, CLI, memori (ketentuan 1 dan 6) |
| B | (isi nama) | Proses, thread, scheduler (ketentuan 2 dan 3) |
| C | (isi nama) | Sinkronisasi dan deadlock (ketentuan 4 dan 5) |
| D | (isi nama) | VFS dan proteksi (ketentuan 7 dan 8), kompilasi bukti uji |

Reviewer silang: D meninjau A, A meninjau B, B meninjau C, C meninjau D.

---

## 9. Dokumentasi AI dan pihak ketiga

| Berkas / bagian | Sumber | Dibantu AI? | Penjelasan perubahan |
|---|---|---|---|
| Seluruh basis kode | xv6-public (MIT) | Tidak | Dasar sistem |
| (isi saat ada perubahan) | | | |

Catat setiap bagian yang dibantu AI (berkas, fungsi, tujuan) saat mengerjakannya.

---

## 10. Keterbatasan

- Proses, bukan thread dalam satu ruang alamat (kecuali `clone` ditambahkan).
- Filesystem berbasis disk image, bukan RAMDisk murni.
- Proteksi memakai mekanisme paging dan ring 0/3 bawaan xv6; tidak ada hak akses per berkas.
- Hanya x86 32-bit dan dijalankan di QEMU.

## 11. Lisensi

xv6 © 2006-2018 Frans Kaashoek, Robert Morris, Russ Cox, MIT (lisensi MIT, lihat `LICENSE`).
Tambahan kelompok dilisensikan sama kecuali ditentukan lain.

## Sinkronisasi dan deadlock

Fitur ini menambahkan empat syscall: `mutex_lock(id)` (24), `mutex_unlock(id)`
(25), `counter_get()` (26), dan `counter_set(value)` (27). Tersedia delapan
mutex yang menidurkan proses yang menunggu melalui `sleep`/`wakeup`; hanya pemilik
mutex yang dapat melepasnya. Mutex yang masih dipegang proses dilepas saat proses
keluar agar proses lain tidak tertahan selamanya.

`race nosync` memperlihatkan lost update pada counter bersama, sedangkan
`race sync` melindungi bagian kritis dengan mutex 0. `deadlock demo` membentuk
circular wait dengan dua mutex lalu menghentikan proses demo; `deadlock fix`
mengambil kedua mutex dalam urutan yang sama untuk mencegah circular wait.

Jalankan di QEMU dengan satu CPU untuk memudahkan pengamatan:

```bash
make qemu-nox CPUS=1
# dari shell SOS:
race nosync
race sync
deadlock demo
deadlock fix
```
