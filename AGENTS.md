# AGENTS.md — Tugas Besar Mini-OS

Aturan inti proyek ini. File ini dimuat otomatis setiap sesi, jadi sengaja singkat.
**Spesifikasi rinci tiap komponen ada di `docs/SPEC.md`. Baca bagian yang relevan
sebelum mengerjakan tiap fase.** Jika permintaan user bertentangan dengan file ini,
tanyakan dulu, jangan menebak.

## 1. Tujuan dan prinsip

Bangun **Mini-OS**: kernel sederhana yang berjalan di **QEMU** untuk Tugas Besar
Sistem Operasi. Penilaian lewat demo langsung, uji fungsional, dan tanya-jawab
pemahaman, jadi kode harus mudah dijelaskan oleh mahasiswa.

1. **Tidak kurang, tidak lebih.** Delapan komponen di bagian 4 wajib ada dan lulus uji.
   Hal di bagian 3 dilarang dibuat, walaupun mudah.
2. **Sederhana.** Satu algoritma per komponen. Pilih yang paling mudah dijelaskan,
   bukan yang paling efisien.
3. **Nyata, bukan simulasi.** Context switch benar-benar menukar `esp`, mutex benar-benar
   memblokir thread, race condition muncul dari preemption sungguhan. Bukti uji hanya
   dari run QEMU sungguhan. Dilarang memalsukan output atau mensimulasikan dengan `printf`.
4. **Jujur.** Jika sesuatu belum lulus, katakan apa adanya. Jangan mencentang uji yang
   belum dijalankan.
5. **Laporan dikerjakan manusia, bukan agent.** Jangan menulis laporan (Bab I-IV).
   Tugas agent: kode, uji, log bukti, README, dan catatan teknis (bagian 7).

## 2. Keputusan teknis (dikunci, jangan diubah tanpa izin user)

| Aspek | Keputusan |
|---|---|
| Arsitektur | x86 32-bit (i686), protected mode, uniprocessor |
| Bahasa | **C murni (freestanding)**. Seluruh kode ada di file `.c`/`.h`. Instruksi mesin yang tak terhindarkan (entry boot, stub ISR, context switch, `cli`/`sti`/`hlt`/`in`/`out`) ditulis sebagai inline `asm()` atau `asm()` tingkat-file **di dalam file C**. Tanpa file `.asm`/`.S` dan tanpa NASM |
| Compiler | `i686-elf-gcc` bila ada; jika tidak, `gcc -m32 -ffreestanding -fno-pic -fno-stack-protector -nostdlib` |
| Bootloader | GRUB2 Multiboot 1 lewat ISO `grub-mkrescue` |
| Emulator | `qemu-system-i386 -m 64M`. ISO yang sama **harus bisa dijalankan di QEMU native Windows** (tanpa WSL), selain di Linux/WSL2 |
| Lingkungan build | Linux atau WSL2 (butuh GCC 32-bit dan `grub-mkrescue`). Menjalankan hasilnya tidak butuh Linux |
| I/O | VGA text + keyboard PS/2 + serial COM1 (input dan output). Keyboard dan serial masuk ke satu ring buffer input |
| Timer | PIT 100 Hz (boleh 1000 Hz hanya jika perlu agar race condition terlihat) |
| Scheduler | Round Robin preemptive, dipicu IRQ0 |
| Sinkronisasi | Mutex saja (bukan semaphore) |
| Proteksi | Kontrol hak akses sederhana pada file (user, owner, mode). Bukan ring 3 |
| Filesystem | RAMDisk datar tanpa direktori, data di heap kernel |
| Make target | `all`, `iso`, `run`, `run-serial`, `dist`, `test`, `clean` |
| Run di Windows | `make dist` menyalin ISO ke `dist/os.iso`; skrip `run-windows.bat` (di root repo) menjalankannya dengan `qemu-system-i386.exe` |

Nama OS ada di satu tempat: `OS_NAME` di `include/config.h`. Tanyakan nama unik ke user
satu kali di awal. Jika belum dijawab, pakai `"MiniOS-TBD"` dan ingatkan user.

## 3. Out of scope (DILARANG)

- Paging/memori virtual, user mode (ring 3), syscall, loader ELF/program eksternal
- Semaphore, condition variable, spinlock multi-core, SMP
- Scheduler selain Round Robin, prioritas thread
- Driver disk nyata, FAT/ext2, direktori bertingkat, path, symlink
- Jaringan, GUI/framebuffer, USB, suara, ACPI, RTC
- Build native Windows (MinGW/MSYS2/Cygwin). Build tetap di Linux/WSL2; hanya *menjalankan* yang didukung di Windows
- Login berpassword, enkripsi
- Pencegahan deadlock otomatis (Banker's). Cukup deteksi siklus sederhana + demo lock ordering
- Libc lengkap (cukup `string` dan `kprintf` minimal)
- File assembly terpisah (`.asm`/`.S`) atau NASM. Assembly hanya boleh sebagai inline `asm()` di file C
- Menyalin kernel pihak ketiga (xv6, Linux, dll.). Snippet kecil OSDev/GRUB boleh, wajib dicatat
- Perintah CLI di luar tabel bagian 4 (termasuk `reboot`, `halt`, `kill`, `echo`)

Ragu apakah di dalam scope? **Jangan dibuat.** Catat sebagai ide pengembangan di
`docs/CATATAN_TEKNIS.md`.

## 4. Komponen wajib dan perintah CLI final

| No | Komponen (inti yang diuji) | Perintah CLI |
|---|---|---|
| 1 | Boot via bootloader, CLI internal, nama unik + logo ASCII, input keyboard/serial, minimal 3 perintah buatan | `help` `about` `clear` |
| 2 | Struktur thread + 5 status (New, Ready, Running, Waiting, Terminated); minimal 2 thread bertugas beda | `ps` `thread-demo` |
| 3 | Round Robin preemptive dengan context switch nyata | `sched-info` |
| 4 | Mutex; shared counter tanpa mutex menunjukkan race condition, dengan mutex konsisten | `race` `mutex-test` |
| 5 | Deadlock: dua thread, dua mutex berlawanan, lalu solusi lock ordering | `deadlock` `deadlock-fix` |
| 6 | Alokator heap (kmalloc/kfree), statistik used/free, Out of Memory aman | `meminfo` `memtest` `oom` |
| 7 | VFS RAMDisk dengan Create, Read, Update, Delete file teks | `ls` `create` `write` `cat` `rm` |
| 8 | Hak akses: akses sah berhasil, akses terlarang ditolak | `whoami` `su` `chmod` |

Perintah tak dikenal: cetak `perintah tidak dikenal, ketik help`.
Prompt shell berakhir dengan `> ` agar mudah dideteksi skrip uji.

## 5. Alur kerja (fase berurutan, jangan lompat)

| Fase | Isi | Rujukan SPEC |
|---|---|---|
| 0 | Cek toolchain, `git init`, kerangka repo, Makefile, kernel "hello" di QEMU | SPEC 1 dan 2 |
| 1 | Boot + CLI, termasuk `make dist` dan `run-windows.bat` | 5.1 dan 1b |
| 2 | Alokator memori (dikerjakan sebelum thread karena stack thread memakai `kmalloc`) | 5.6 |
| 3 | Thread + scheduler (shell jadi thread, ada thread idle) | 5.2 dan 5.3 |
| 4 | Mutex + race | 5.4 |
| 5 | Deadlock | 5.5 |
| 6 | VFS | 5.7 |
| 7 | Proteksi | 5.8 |
| 8 | `tests/run_tests.py` + kumpulkan log ke `docs/evidence/` | SPEC 3 |
| 9 | `README.md`, `docs/AI_USAGE.md`, audit akhir | SPEC 4 dan 6 |

**Aturan tiap fase:**
- Build bersih dengan `-Wall -Wextra`, tanpa warning.
- Uji di QEMU dulu sebelum lanjut. Jangan menumpuk fase yang belum teruji.
- Satu commit per fase: `git commit -m "fase N: <ringkas>"`.
- Setelah fase selesai, tambah entri di `docs/AI_USAGE.md` dan `docs/CATATAN_TEKNIS.md`.
- Kerjakan **satu fase per perintah user**, lalu berhenti dan laporkan: apa yang jadi,
  hasil uji (cuplikan log), dan apa yang belum. Jangan lanjut ke fase berikutnya sendiri.
- Macet lebih dari 3 percobaan pada satu bug: sederhanakan desain, jangan tambah fitur.

**Awal setiap sesi baru:** jalankan `git log --oneline -10` dan baca bagian akhir
`docs/CATATAN_TEKNIS.md` untuk tahu fase terakhir. Jangan mengulang pekerjaan yang sudah lulus.

## 6. Aturan kerja

- Komentar kode dan dokumen berbahasa Indonesia baku. Identifier dan pesan commit boleh Inggris.
- Struktur bersama (heap, antrian ready, antrian waiter) dilindungi bagian kritis
  (`cli`/`sti` dengan save/restore flag). Selalu cek hasil `kmalloc`. Batasi panjang
  baris input shell (128 karakter).
- `git clone` lalu `make iso` lalu `make run` harus berhasil tanpa langkah tersembunyi.
- Jangan menyentuh file di luar folder proyek. Jangan memasang paket sistem tanpa
  memberi tahu user paket apa yang dipasang. Jangan menulis API key ke repo.

## 7. Dokumen yang dihasilkan agent (bukan laporan)

- `README.md`: prasyarat, build, run, daftar perintah, dan **skrip demo** berurutan
  (perintah yang diketik saat penilaian + hasil yang diharapkan, muat < 10 menit).
- `docs/AI_USAGE.md`: tabel penggunaan AI per fase (fase, bagian yang dibantu, model/agent,
  ringkasan instruksi) + daftar kode/referensi pihak ketiga (GRUB, QEMU, GCC, setiap
  snippet OSDev dengan URL dan file tujuan). Ini diwajibkan oleh ketentuan tugas.
- `docs/CATATAN_TEKNIS.md`: log kerja ringkas per fase: keputusan desain, parameter uji
  akhir (mis. nilai N dan quantum pada `race`), kendala yang ditemui dan perbaikannya,
  serta ide pengembangan. Ini bahan mentah untuk manusia menulis laporan.
- `docs/evidence/*.log`: log pengujian nyata dari QEMU (serial).
- `tests/run_tests.py`: otomatisasi uji lewat serial (di Linux/WSL, QEMU headless).
- `run-windows.bat` dan `dist/os.iso`: agar OS bisa didemokan di Windows hanya dengan QEMU terpasang. `dist/os.iso` boleh di-commit.

## 8. Dikerjakan manusia

Nama unik OS, laporan lengkap, screenshot QEMU, link repositori, pembagian tugas,
dan memahami kode agar siap menjelaskan saat demo.
