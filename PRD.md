# PRD S-OS (Mini-OS) - Tugas Besar Sistem Operasi

Nov 3, 2026 · @Reihan

## 1. Ringkasan dan tujuan

S-OS adalah kernel x86 32-bit bare-metal yang boot langsung di QEMU, punya shell internal berlogo ASCII, dan mendemonstrasikan delapan konsep sistem operasi lewat perintah yang bisa dijalankan saat demo: thread, penjadwalan preemptive, sinkronisasi, deadlock, alokator memori, VFS, dan proteksi akses.

**Masalah yang diselesaikan.** Tugas Besar mengharuskan kelompok membuktikan pemahaman struktur OS lewat kernel nyata, bukan simulasi di atas Linux atau Windows. Penilaian lewat demonstrasi langsung, pengujian fungsional, dan verifikasi pemahaman tiap anggota.

**CPMK.** Mahasiswa mampu memahami struktur sistem operasi, proses dan thread, penjadwalan CPU, sinkronisasi, manajemen memori, media penyimpanan, dan keamanan dalam desain sistem operasi.

**Tujuan produk**

- Boot di QEMU tanpa bantuan OS host dan menampilkan shell bernama unik **S-OS Shell** dengan logo ASCII.
- Lolos 8 ketentuan minimum di PDF, masing-masing dengan skenario uji yang bisa diulang di depan penguji.
- Setiap fitur dapat dipicu dari CLI, sehingga tidak perlu mengubah dan meng-compile ulang kode saat demo.
- Setiap anggota dapat menjelaskan arsitektur dan bagian yang ia kembangkan.

**Pengguna.** Mahasiswa kelompok (pengembang), dosen dan penguji (penilai demo), dan pembaca laporan.

## 2. Ruang lingkup dan ketentuan umum

S-OS mencakup kernel, driver dasar, shell, dan modul demo untuk 8 ketentuan minimum; hal di luar itu sengaja tidak dikerjakan agar waktu terpakai pada pembuktian konsep.

**Ketentuan umum dari PDF**

1. Kernel sederhana yang berjalan di QEMU atau sejenisnya, bukan aplikasi simulasi di atas Linux atau Windows.
2. Bahasa bebas (C, Rust, Assembly, C++); penggunaan Generative AI diizinkan dan wajib didokumentasikan.
3. Shell internal dengan nama unik dan logo ASCII saat booting.
4. Penilaian lewat demonstrasi langsung, pengujian fungsional, dan verifikasi pemahaman.
5. Setiap anggota memahami arsitektur dan dapat menjelaskan bagian yang dikembangkan.

**Dalam ruang lingkup**

- Boot via Multiboot, driver VGA, serial, dan keyboard PS/2.
- Thread kernel, scheduler preemptive dengan context switch asli, mutex dan semaphore, demo race condition dan deadlock.
- Alokator heap dengan alokasi dan pelepasan, VFS berbasis RAMDisk dengan CRUD, dan kontrol hak akses.

**Di luar ruang lingkup (non-goals)**

- Driver disk, jaringan, USB, dan GUI.
- Proses user dengan program ELF dan sistem panggilan penuh.
- Multicore (SMP) dan 64-bit.
- Kompatibilitas POSIX.

**Asumsi**

- Kelompok memakai x86 32-bit dengan GCC, NASM, dan QEMU di WSL.
- Demo dilakukan di QEMU pada laptop kelompok.
- Mekanisme proteksi dipilih berupa kontrol hak akses sederhana (user dan owner di VFS); pemisahan ring 0 dan ring 3 menjadi stretch goal.

## 3. Lingkungan target dan toolchain

S-OS dibangun dengan C dan Assembly NASM untuk x86 32-bit (i386), di-compile di WSL Ubuntu, dan dijalankan di QEMU.

| Komponen | Pilihan | Keterangan |
| --- | --- | --- |
| Arsitektur | x86 32-bit (i386), protected mode | Sesuai kode awal yang sudah ada |
| Bahasa | C (kernel, driver) dan Assembly NASM (boot, context switch, ISR stub) | `-m32 -ffreestanding` |
| Compiler dan linker | GCC (`gcc-multilib`), `ld -m elf_i386` | Linker script menempatkan kernel di 1 MB |
| Assembler | NASM (`-f elf32`) |  |
| Bootloader | Multiboot 1 (header di `boot.asm`) | QEMU `-kernel` membaca langsung; GRUB opsional untuk ISO |
| Emulator | QEMU `qemu-system-x86_64` atau `qemu-system-i386` | `-serial stdio` untuk input dan log |
| Host | Windows dengan WSL Ubuntu | `make`, `nasm`, `build-essential`, `qemu-system-x86` |
| Repositori | GitHub | `.gitignore` untuk `*.o`, `mini-os.bin`, `mini-os.iso` |

**Perintah build dan jalankan**

```bash
make clean && make      # menghasilkan mini-os.bin
make run                # qemu-system-x86_64 -kernel mini-os.bin -serial stdio
```

Catatan: jika jendela QEMU tidak muncul di WSL, jalankan `qemu-system-x86_64 -kernel mini-os.bin -serial stdio -display none` dan gunakan terminal sebagai konsol.

## 4. Arsitektur dan struktur proyek

&#91;embedded content: arsitektur S-OS · 6 lapisan\]

S-OS berlapis: shell memanggil lima layanan kernel, yang berjalan di atas lapisan interupsi, driver, dan boot. Interupsi timer (IRQ0) dari PIT memanggil scheduler untuk preemption, dan output shell ditulis ke VGA dan serial sekaligus.

**Struktur folder.** Berkas bertanda (baru) belum ada di kode awal.

```text
S-OS/
├── Makefile
├── boot/      boot.asm, linker.ld, isr.asm (baru), switch.asm (baru)
├── drivers/   vga.c, serial.c, keyboard.c (baru), timer.c (baru)
├── kernel/
│   ├── include/  kernel.h, cli.h, task.h, sync.h, memory.h, vfs.h, protect.h, idt.h (baru)
│   └── src/      main.c, cli.c, task.c, sync.c, memory.c, vfs.c, protect.c, idt.c (baru)
└── scripts/   grub.cfg
```

**Struktur data dan algoritma utama**

- **TCB thread:** id, nama, state, prioritas, ESP tersimpan, fungsi entry, penunjuk antrian; daftar thread siap dikelola sebagai antrian melingkar.
- **Scheduler:** Round Robin dengan quantum dalam hitungan tick PIT; saat tick habis, ISR memilih thread Ready berikutnya dan memanggil context switch.
- **Mutex dan semaphore:** nilai atau pemilik, ditambah antrian tunggu; lock gagal memindahkan thread ke Waiting, unlock memindahkannya ke Ready.
- **Alokator:** daftar blok bebas dengan header (ukuran dan status), first-fit, pemecahan blok, dan penggabungan blok bersebelahan saat `kfree`.
- **VFS:** tabel berkas tetap berisi nama, data, ukuran, owner, dan mode, dengan pencocokan nama persis.
- **Proteksi:** tabel pengguna dan pengguna aktif; setiap operasi VFS memeriksa owner dan mode sebelum dijalankan.

## 5. Kebutuhan fungsional

Kebutuhan disusun mengikuti urutan 8 ketentuan minimum di PDF; kolom kanan adalah kriteria penerimaan yang diperagakan saat demo. Angka seperti frekuensi timer dan ukuran heap adalah usulan desain dan boleh disesuaikan.

| ID | Kebutuhan | Kriteria penerimaan |
| --- | --- | --- |
| FR-1.1 | Bootloader (Multiboot) memuat kernel ke RAM lalu menjalankan shell internal | OS booting di QEMU sampai prompt `S-OS>` tanpa crash |
| FR-1.2 | Logo ASCII "S-OS" dan nama shell unik tampil saat booting | Logo terlihat di layar VGA dan serial |
| FR-1.3 | CLI menerima input keyboard atau serial, dengan parser perintah berbasis perbandingan string penuh | Minimal 3 perintah buatan kelompok berjalan (target 12 atau lebih, lihat bagian 6); perintah salah ditolak dengan pesan |
| FR-2.1 | Struktur data thread (TCB): id, nama, state, prioritas, stack pointer, fungsi entry | `tasks` menampilkan semua thread beserta state |
| FR-2.2 | Mesin status thread New, Ready, Running, Waiting, Terminated dengan transisi yang dicatat | Perubahan status terlihat di `tasks` saat thread dibuat, berjalan, menunggu mutex, dan selesai |
| FR-2.3 | Pembuatan thread kernel dari CLI dengan tugas berbeda | Minimal 2 thread berbeda (misalnya penghitung dan pencetak) berjalan bersamaan |
| FR-3.1 | Scheduler preemptive Round Robin berbasis interrupt timer (PIT, usulan 100 Hz) dengan time quantum | Thread berganti giliran tanpa memanggil `yield` secara eksplisit |
| FR-3.2 | Context switch nyata di Assembly: simpan dan pulihkan register serta ESP, tiap thread punya stack sendiri | Counter jumlah context switch di `sched` terus bertambah; dua thread mencetak bergantian |
| FR-4.1 | Mutex yang memblokir thread (state Waiting dan antrian tunggu) dan semaphore | Thread yang gagal mengunci berpindah ke Waiting, lalu Ready saat dilepas |
| FR-4.2 | Demo shared counter dua thread, mode tanpa dan dengan sinkronisasi | Tanpa mutex hasil kurang dari nilai yang diharapkan (race terbukti); dengan mutex hasil tepat |
| FR-5.1 | Demo deadlock: dua thread, dua mutex, urutan pengambilan berlawanan | Kedua thread berstatus Waiting selamanya, terlihat di `tasks` |
| FR-5.2 | Demo pencegahan: kedua thread mengambil mutex dengan urutan yang sama | Kedua thread selesai (Terminated); penjelasan circular wait terpatahkan |
| FR-6.1 | Alokator heap dinamis dengan `kmalloc` dan `kfree` yang benar-benar melepas blok (free-list, split dan merge blok bersebelahan) | Blok yang dilepas dapat dialokasikan lagi |
| FR-6.2 | Statistik memori dalam byte: total, terpakai, tersedia | `meminfo` berubah setelah alokasi dan kembali setelah pelepasan |
| FR-6.3 | Penanganan Out of Memory tanpa kernel crash | Alokasi melebihi sisa heap mengembalikan NULL dan pesan error; shell tetap hidup |
| FR-7.1 | VFS berbasis RAMDisk: tabel berkas dengan nama, ukuran, isi, owner, mode | Berkas bertahan selama OS menyala |
| FR-7.2 | CRUD berkas teks dari CLI: buat, baca, ubah (tulis dan tambah), hapus, daftar | Semua operasi diperagakan berurutan; nama dicocokkan persis, bukan sebagian |
| FR-7.3 | Penanganan galat VFS: berkas tidak ada, nama ganda, penyimpanan penuh | Pesan error jelas, tanpa crash |
| FR-8.1 | Kontrol hak akses sederhana: pengguna (`root`, `user`, `guest`), owner dan mode baca/tulis per berkas, perintah `login` atau `su` | Pengguna terdaftar dapat berganti identitas |
| FR-8.2 | Penegakan hak akses di operasi VFS | Akses diizinkan berhasil; akses tidak diizinkan ditolak dengan `Permission denied`; `prot test` menunjukkan keduanya |

**Catatan desain**

- Modul demo race condition dan deadlock memakai thread dan mutex yang sama dengan FR-2 sampai FR-4, sehingga hasilnya benar-benar dihasilkan oleh scheduler, bukan teks tetap.
- Mutex memakai antrian tunggu dan state Waiting; spinlock hanya dipakai di dalam kernel untuk melindungi struktur data mutex itu sendiri.
- Stretch goal proteksi: ring 3 dengan GDT, TSS, dan paging; akses ke alamat kernel dari mode user memicu page fault yang ditangkap kernel.

## 6. Spesifikasi CLI (S-OS Shell)

Shell bernama **S-OS Shell** dengan prompt `S-OS>`, menerima input dari keyboard PS/2 dan serial, dan menulis output ke VGA dan serial sekaligus. Perintah dipecah menjadi token dan dicocokkan dengan `strcmp` penuh, sehingga `helpxyz` ditolak.

| Perintah | Fungsi | Memperagakan |
| --- | --- | --- |
| `help` | Daftar perintah | FR-1.3 |
| `version`, `about` | Versi dan nama kelompok S-OS | FR-1.2 |
| `clear` | Bersihkan layar dan tampilkan ulang logo | FR-1.3 |
| `spawn <a\|b\|c>` | Buat kernel thread dengan tugas A, B, atau C | FR-2.3 |
| `tasks` | Tabel thread: id, nama, state, prioritas | FR-2.1, FR-2.2 |
| `sched` | Algoritma, quantum, dan jumlah context switch | FR-3.1, FR-3.2 |
| `race nosync` | Dua thread menambah shared counter tanpa kunci | FR-4.2 |
| `race sync` | Ulangi dengan mutex, bandingkan hasil | FR-4.2 |
| `deadlock demo` | Dua thread dan dua mutex dengan urutan berlawanan | FR-5.1 |
| `deadlock fix` | Urutan pengambilan mutex konsisten | FR-5.2 |
| `meminfo` | Total, terpakai, dan tersedia (byte) | FR-6.2 |
| `memtest` | Alokasi dan pelepasan bertahap, lalu statistik | FR-6.1 |
| `memtest oom` | Alokasi berlebih sampai habis, kernel tetap hidup | FR-6.3 |
| `ls` | Daftar berkas, ukuran, owner, mode | FR-7.2 |
| `touch <f>`, `write <f> <teks>`, `append <f> <teks>`, `cat <f>`, `rm <f>` | CRUD berkas teks | FR-7.2, FR-7.3 |
| `whoami`, `login <user>` | Lihat dan ganti pengguna | FR-8.1 |
| `chmod <f> <mode>` | Ubah mode berkas | FR-8.1 |
| `prot test` | Akses diizinkan dan ditolak dalam satu skenario | FR-8.2 |

**Logo ASCII (rancangan)**

```text
  ____        ___  ____
 / ___|      / _ \/ ___|
 \___ \ ____| | | \___ \
  ___) |_____| |_| |___) |
 |____/       \___/|____/
        S-OS Shell
```

## 7. Non-fungsional dan rencana pengujian

Setiap kebutuhan fungsional punya satu skenario uji di QEMU yang dapat diulang di depan penguji; hasilnya menjadi tangkapan layar atau log untuk Bab III laporan.

**Kebutuhan non-fungsional**

- **Stabilitas:** kernel tidak crash pada input salah, memori habis, atau berkas tidak ada.
- **Reprodusibilitas:** `make clean && make run` dari repositori bersih menghasilkan kernel yang sama.
- **Keterbacaan:** kode terbagi per modul (boot, driver, kernel) dengan komentar penjelas; tiap anggota dapat menjelaskan modulnya.
- **Observabilitas:** setiap demo mencetak status yang cukup (state thread, counter, byte memori) agar hasil dapat diverifikasi.
- **Ukuran:** image kernel kecil dan boot tanpa disk; RAM QEMU default (128 MB atau lebih) cukup.
- **Dokumentasi AI:** setiap bagian kode yang dibantu Generative AI dicatat untuk lampiran.

**Rencana pengujian**

| ID | Skenario | Langkah | Hasil yang diharapkan |
| --- | --- | --- | --- |
| T1 | Boot dan CLI | `make run`, ketik `help`, `version`, `about` | Logo tampil, prompt `S-OS>`, 3 perintah atau lebih berjalan |
| T2 | Thread dan status | `spawn a`, `spawn b`, `tasks` berulang | Dua thread berbeda, state berubah antara Ready, Running, Waiting, Terminated |
| T3 | Preemption | Jalankan dua thread tanpa `yield`, lalu `sched` | Output bergantian dan counter context switch naik |
| T4 | Race condition | `race nosync` lalu `race sync` | Hasil nosync kurang dari target; hasil sync sama dengan target |
| T5 | Deadlock | `deadlock demo`, lalu `tasks`; kemudian `deadlock fix` | Demo: kedua thread Waiting; fix: kedua Terminated |
| T6 | Alokator | `meminfo`, `memtest`, `meminfo` | Terpakai naik saat alokasi dan turun ke semula setelah pelepasan |
| T7 | Out of Memory | `memtest oom`, lalu `meminfo` dan `help` | Pesan OOM, shell tetap merespons |
| T8 | VFS CRUD | `touch`, `write`, `cat`, `append`, `cat`, `rm`, `ls` | Isi berubah sesuai operasi; berkas hilang setelah `rm` |
| T9 | Proteksi | `login guest`, tulis berkas milik root, lalu `login root` dan ulangi | Guest ditolak (`Permission denied`), root berhasil |

Setiap uji dijalankan minimal dua kali; hasil dan kendala dicatat untuk Bab III.

## 8. Status kode saat ini dan celah

Dari pemeriksaan `Mini_OS.zip` (sekitar 760 baris), hanya boot dan CLI yang hampir lengkap; enam dari delapan ketentuan masih berupa kerangka atau teks tetap dan belum lolos pengujian PDF.

| Ketentuan | Status | Celah yang harus ditutup |
| --- | --- | --- |
| 1. Boot dan CLI | Hampir lengkap | Multiboot, VGA, serial, logo, dan 6 perintah sudah ada. Tambah driver keyboard PS/2, parser `strcmp`, output ke VGA dan serial, nama shell S-OS, dan perintah baru |
| 2. Thread | Parsial | Struct dan 5 state ada. Belum ada thread yang dibuat dan dijalankan, state Waiting tidak dipakai, tidak ada stack per thread |
| 3. Scheduler | Belum jalan | `schedule()` hanya mengubah penanda state. Perlu GDT, IDT, PIC, PIT, ISR, context switch Assembly |
| 4. Sinkronisasi | Stub | Spinlock ada, tetapi `test_race_condition()` hanya mencetak teks. Perlu mutex dengan antrian tunggu dan demo dua thread |
| 5. Deadlock | Stub | `test_deadlock_scenario()` hanya mencetak teks. Perlu demo nyata dan versi pencegahan |
| 6. Alokator | Lemah | Bump allocator, `kfree()` kosong, `meminfo` hanya menampilkan `>0 KB`. Perlu free-list dan statistik byte |
| 7. VFS | Fungsi ada | CRUD di kode, tetapi hanya `ls` di CLI. Pencocokan nama berbasis awalan harus diganti pencocokan penuh |
| 8. Proteksi | Stub | Hanya membandingkan role dan mencetak teks. Perlu owner dan mode berkas serta penegakan di VFS |

Temuan tambahan: file `.o` dan `mini-os.bin` ikut terkemas dan sebaiknya masuk `.gitignore`; `make run` memakai `-kernel` sehingga `grub.cfg` hanya relevan untuk target ISO.

## 9. Rencana kerja, pembagian tugas, dan risiko

&#91;embedded content: jadwal usulan 5 minggu · 2 jalur paralel\]

Thread dan scheduler (jalur inti) adalah ketergantungan terbesar: sinkronisasi dan deadlock baru dapat diuji setelah context switch berjalan. Memori, VFS, dan proteksi tidak bergantung pada scheduler sehingga dikerjakan paralel. Lima minggu adalah usulan; sesuaikan dengan tenggat dosen.

**Pembagian tugas (usulan untuk 4 anggota)**

| Anggota | Modul utama | Reviewer silang |
| --- | --- | --- |
| A | Boot, driver, CLI (FR-1), repositori dan build, laporan Bab I | B |
| B | Interupsi, thread, scheduler (FR-2, FR-3) | C |
| C | Sinkronisasi, deadlock (FR-4, FR-5), alokator memori (FR-6) | D |
| D | VFS dan proteksi (FR-7, FR-8), laporan Bab III | A |

Setiap modul punya pengembang dan reviewer, sehingga dua orang dapat menjelaskannya saat verifikasi pemahaman. Isi final daftar ini masuk Lampiran 4.

**Risiko**

| Risiko | Dampak | Mitigasi |
| --- | --- | --- |
| Interupsi atau context switch salah (QEMU reboot terus atau triple fault) | Scheduler tidak berjalan | Bangun bertahap: ISR dulu tanpa switch, lalu switch; log lewat serial; commit setiap versi yang bekerja |
| Race condition tidak muncul (hasil selalu benar) | Demo tidak meyakinkan | Pecah `counter++` menjadi baca, tambah, tulis dengan variabel `volatile`, iterasi besar, ulangi sampai terlihat |
| Jendela QEMU tidak menerima input di WSL | Demo gagal | Sediakan driver keyboard PS/2 dan input serial; latihan di laptop yang dipakai demo |
| Anggota tidak menguasai modul rekan | Nilai verifikasi pemahaman turun | Reviewer silang dan sesi saling menjelaskan sebelum demo |
| Penggunaan AI tidak tercatat | Melanggar ketentuan umum | Catat bagian kode dan perintah yang dibantu AI sejak awal untuk Lampiran 3 |

## 10. Deliverables

Kelompok menyerahkan kernel yang dapat didemokan, repositori kode, dan laporan sekitar 10 sampai 15 halaman di luar lampiran, dengan format yang ditetapkan di PDF.

| Bagian | Isi | Sumber di PRD |
| --- | --- | --- |
| Bab I Pendahuluan | Deskripsi singkat S-OS dan fitur utama; bahasa, toolchain, dan lingkungan uji | Bagian 1 dan 3 |
| Bab II Rancangan dan Implementasi | Diagram arsitektur, struktur data dan algoritma, cara kerja tiap komponen: booting dan CLI, proses dan thread, penjadwalan, sinkronisasi dan race condition, deadlock, manajemen memori, sistem berkas, keamanan | Bagian 4 dan 5 |
| Bab III Pengujian dan Hasil | Skenario uji tiap komponen, bukti tangkapan layar atau log, hasil, kendala, dan perbaikan | Bagian 7 |
| Bab IV Penutup | Komponen yang berhasil dan belum, ringkasan hasil uji, keterbatasan, rekomendasi | Bagian 8 |
| Lampiran 1 | Tautan repositori GitHub atau berkas source code |  |
| Lampiran 2 | Petunjuk singkat build dan menjalankan S-OS | Bagian 3 |
| Lampiran 3 | Dokumentasi penggunaan AI dan kode pihak ketiga |  |
| Lampiran 4 | Pembagian tugas tiap anggota | Bagian 9 |

**Kriteria selesai (definition of done)**

- Semua skenario T1 sampai T9 lolos di QEMU dan terdokumentasi dengan bukti.
- Repositori bersih: `.gitignore` terpasang, `make clean && make run` berhasil dari clone baru.
- Setiap anggota dapat menjelaskan arsitektur dan modul yang dikerjakannya saat verifikasi pemahaman.
- Laporan Bab I sampai IV dan keempat lampiran lengkap.
