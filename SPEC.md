# SPEC — Spesifikasi Rinci Mini-OS

Pelengkap `AGENTS.md`. Baca **hanya bagian fase yang sedang dikerjakan**. Aturan inti,
keputusan teknis, dan daftar larangan ada di `AGENTS.md` dan tetap berlaku.

Setiap komponen punya **Rancangan** dan **DoD** (Definition of Done). Komponen dianggap
selesai hanya jika semua poin DoD terpenuhi dan log buktinya tersimpan di `docs/evidence/`.

---

## 1. Persiapan (Fase 0)

Pengecekan toolchain (laporkan mana yang belum ada ke user):

```
qemu-system-i386  grub-mkrescue  xorriso  mformat(mtools)  gcc(-m32)  make  git  python3
```

Pada Ubuntu/Debian/WSL, paket yang umum dibutuhkan:
`build-essential qemu-system-x86 grub-pc-bin grub-common xorriso mtools gcc-multilib git python3`.

Tes cepat `gcc -m32`: kompilasi file kosong `-ffreestanding -c`. Jika gagal, pasang
`gcc-multilib` atau bangun cross-compiler `i686-elf-gcc`. Beri tahu user sebelum memasang paket.

Catatan Windows: proses **build** tetap di Linux/WSL2 (compiler 32-bit dan `grub-mkrescue` tidak
praktis di Windows native). Proses **menjalankan** didukung di Windows native lewat QEMU for Windows,
lihat bagian 1b. Bila terpasang, QEMU Windows bisa dipanggil dari WSL di
`/mnt/c/Program Files/qemu/qemu-system-i386.exe` (untuk pengecekan; ISO harus diberi path Windows).

## 1b. Menjalankan di Windows (dikerjakan di Fase 1)

- Target `make dist`: bangun ISO bila perlu, lalu salin ke `dist/os.iso` (nama tetap `os.iso`, agar skrip
  Windows tidak perlu diubah saat nama OS berganti). `dist/os.iso` boleh di-commit (ukuran kecil).
- `run-windows.bat` di root repo:
  1. Cari `qemu-system-i386.exe` di PATH; jika tidak ada, coba `C:\Program Files\qemu\qemu-system-i386.exe`.
  2. Jika tidak ketemu, tampilkan pesan Indonesia yang jelas (QEMU belum terpasang atau belum ada di PATH) lalu `pause`.
  3. Jalankan `qemu-system-i386.exe -cdrom "%~dp0dist\os.iso" -m 64M`. **Jangan** memakai opsi akselerasi
     (`-accel whpx/kvm/haxm`); emulasi software sudah cukup untuk kernel kecil dan lebih andal.
  4. Ujung baris file `.bat` memakai CRLF.
- Input di jendela QEMU Windows memakai keyboard PS/2 (tidak perlu serial). Serial di Windows (`-serial stdio`)
  opsional dan tidak diwajibkan; pengujian otomatis tetap dilakukan di Linux/WSL.
- Verifikasi: jika QEMU Windows terjangkau dari WSL, agent boleh mencoba boot ISO lewat itu. Jika tidak,
  agent **menulis jujur** bahwa uji Windows perlu dikonfirmasi manusia (jangan mengaku sudah lulus).

## 2. Struktur repositori (panduan, nama boleh disesuaikan tipis)

```
.
├── AGENTS.md
├── README.md
├── Makefile
├── linker.ld
├── grub/grub.cfg
├── include/                  # *.h, termasuk config.h (OS_NAME, HEAP_SIZE, TIME_QUANTUM_TICKS, dll.)
├── src/
│   ├── boot/boot.c           # header multiboot, entry (asm tingkat-file), stack awal
│   ├── arch/                 # gdt.c idt.c isr.c pic.c pit.c      # isr.c: stub ISR via asm tingkat-file
│   ├── drivers/              # vga.c serial.c keyboard.c
│   ├── lib/                  # string.c kprintf.c
│   ├── mm/kmalloc.c
│   ├── kernel/               # kmain.c shell.c thread.c sched.c context.c mutex.c demo_*.c
│   ├── fs/ramfs.c
│   └── security/access.c
├── tests/run_tests.py
└── docs/
    ├── SPEC.md  AI_USAGE.md  CATATAN_TEKNIS.md
    └── evidence/
```

---

## 5.1 Bootstrapping dan CLI Kernel (Fase 1)

**Wajib:** bootloader memuat kernel ke RAM, kernel menjalankan CLI internal yang menerima
input keyboard atau serial QEMU. Shell punya nama unik dan logo ASCII saat booting.

**Rancangan:**
- `boot.c`: header Multiboot (struct konstan di section `.multiboot`), entry point lewat `asm()` tingkat-file yang menyetel stack lalu memanggil `kmain`.
- `kmain`: init VGA, serial, GDT, IDT, PIC, PIT, lalu banner (logo ASCII + `OS_NAME` + versi),
  lalu shell. Heap dan scheduler ditambahkan di fase berikutnya.
- Input keyboard dan serial masuk ke satu ring buffer. Output ke VGA **dan** serial,
  agar log bisa ditangkap otomatis.
- Prompt berakhir `> ` dan sebaiknya menampilkan user aktif (setelah fase 7).
- Handler eksepsi CPU (0-31) minimal: cetak nama eksepsi lalu halt.
- Setelah fase 3, shell berjalan sebagai thread kernel dan tetap responsif.

**DoD:**
- [ ] `make run` dan `make run-serial` booting sampai prompt.
- [ ] `make dist` menghasilkan `dist/os.iso`, dan `run-windows.bat` ada serta sesuai bagian 1b.
- [ ] ISO yang sama booting di QEMU Windows (dikonfirmasi agent bila bisa, atau ditandai "perlu dicek manusia").
- [ ] Banner berisi logo ASCII dan nama unik OS.
- [ ] Minimal 3 perintah buatan kelompok berjalan (`help`, `about`, `clear`, dst.).
- [ ] Input lewat keyboard **dan** lewat serial sama-sama berhasil (bukti di log).

---

## 5.6 Alokator Memori Dinamis (Fase 2)

**Wajib:** alokasi dan pelepasan memori. Uji: perubahan memori terpakai/tersedia,
bukti memori dapat dilepas, penanganan Out of Memory tanpa kernel crash.

**Rancangan:**
- Heap statis `HEAP_SIZE` (default 1 MiB, di `config.h`) pada area dari `linker.ld`.
- **Free list first-fit**, header blok (`size`, `free`, `next`), **split** saat sisa
  cukup besar, **coalesce** blok bebas bersebelahan saat `kfree`.
- `kmalloc` mengembalikan `NULL` bila tidak cukup (tanpa panic). `kfree(NULL)` aman.
  Alignment minimal 8 byte.
- Seluruh operasi dilindungi `cli`/`sti` save/restore (nanti ada preemption).
- Statistik: `total`, `used`, `free`, jumlah blok teralokasi, blok bebas terbesar.

**Perintah:**
- `meminfo`: cetak statistik.
- `memtest`: alokasi 3 blok (mis. 1 KiB, 4 KiB, 16 KiB) lalu `meminfo`; bebaskan blok tengah
  lalu `meminfo`; alokasi lagi (menunjukkan reuse) lalu `meminfo`; bebaskan semua lalu
  `meminfo` **kembali ke angka awal**.
- `oom`: alokasi blok 4 KiB berulang sampai `kmalloc` mengembalikan `NULL`. Rantai blok
  disimpan **di dalam blok itu sendiri** (jangan alokasi array pelacak dari heap). Cetak
  jumlah blok dan `Out of Memory ditangani`, bebaskan semua, verifikasi memori kembali
  ke baseline. Kernel tidak boleh crash.

**DoD:**
- [ ] `meminfo` menampilkan used/free yang berubah sesuai alokasi dan pelepasan.
- [ ] `memtest`: angka akhir sama dengan angka awal (bukti free + coalesce).
- [ ] `oom`: OOM tertangani, shell tetap hidup, memori pulih ke baseline.

---

## 5.2 Pengelolaan Proses dan Thread (Fase 3)

**Wajib:** struktur data thread dan mekanisme status. Uji: minimal 2 kernel thread
bertugas berbeda, perubahan status **New, Ready, Running, Waiting, Terminated** terlihat.

**Rancangan:**
- `struct thread` (TCB): `tid`, `name`, `state`, `esp` tersimpan, pointer stack (4 KiB dari
  `kmalloc`), `entry`, `arg`, `wake_tick`, pointer `next`, `cpu_ticks`.
- Fungsi: `thread_create`, `thread_exit`, `thread_sleep(ms)`, `thread_state_name`, `thread_dump`.
- Semua perubahan status lewat satu fungsi `thread_set_state()` yang mencetak jejak
  `[TRACE] t=<tick> tid=<n> '<name>': <LAMA> -> <BARU>` bila flag trace aktif. Flag
  hanya aktif saat demo thread/deadlock.
- Makna status: `NEW` (TCB dibuat, belum di antrian), `READY` (di antrian), `RUNNING`
  (di CPU), `WAITING` (tidur via `thread_sleep` atau terblokir mutex), `TERMINATED` (selesai;
  stack dibebaskan di scheduling berikutnya).
- Thread **idle** (loop `hlt`) selalu ada agar selalu ada thread runnable, termasuk saat
  semua thread lain terblokir (penting untuk demo deadlock).

**Perintah:** `ps` (tid, nama, status, cpu_ticks, termasuk `shell` dan `idle`) dan `thread-demo`.

**`thread-demo`:** dua thread dengan tugas berbeda:
- `worker-A`: cetak progres 1..5 dengan `thread_sleep` di antaranya (memperlihatkan **WAITING**).
- `worker-B`: busy-loop komputasi (mis. hitung bilangan prima) **tanpa yield**
  (memperlihatkan **READY↔RUNNING** akibat preemption).
Demo mencetak snapshot `thread_dump` di beberapa titik dan menunggu keduanya `TERMINATED`.

**DoD:**
- [ ] Log menampilkan kelima status untuk thread demo.
- [ ] Dua thread menjalankan tugas yang jelas berbeda.
- [ ] `ps` menampilkan data lengkap termasuk `shell` dan `idle`.

---

## 5.3 Penjadwalan CPU Preemptive (Fase 3)

**Wajib:** Round Robin preemptive. Harus benar-benar mengatur giliran CPU via context
switching, bukan simulasi `printf`.

**Rancangan:**
- IRQ0 (PIT): tambah `ticks`, kurangi sisa quantum thread berjalan; bila habis panggil `schedule()`.
- `context.c`: `context_switch(old_esp_ptr, new_esp)` (fungsi `naked` atau `asm()` tingkat-file, tetap di file C) menyimpan register callee-saved
  (`ebx`, `esi`, `edi`, `ebp`), menukar `esp`, memulihkan, lalu `ret`.
- Thread baru diberi frame stack awal sehingga switch pertama "kembali" ke trampoline yang
  mengaktifkan interrupt, memanggil `entry(arg)`, lalu `thread_exit()`.
- Antrian ready: linked list FIFO. Quantum: `TIME_QUANTUM_TICKS` di `config.h`.
- Bagian kritis dilindungi `cli`/`sti` save/restore.
- Penghitung: `total_ticks`, `total_context_switches`.

**Perintah:** `sched-info`: cetak algoritma (Round Robin), quantum (ms), total ticks, total
context switch.

**DoD:**
- [ ] Dua thread busy-loop tanpa `yield` tetap bergantian (output interleaved di log).
- [ ] `sched-info`: `total_context_switches` bertambah antara dua pemanggilan.
- [ ] Shell tetap responsif saat thread komputasi berjalan.
- [ ] Context switch benar-benar instruksi assembly (inline di file C) yang menukar `esp`.

---

## 5.4 Sinkronisasi (Mutex) dan Race Condition (Fase 4)

**Wajib:** mutex untuk melindungi data bersama. Uji: dua thread pada shared counter,
bandingkan tanpa dan dengan sinkronisasi.

**Rancangan:**
- `struct mutex`: `locked`, `owner` (tid), antrian `waiters`, `id` (untuk lock ordering).
- `mutex_lock`: bebas lalu diambil. Terkunci lalu thread masuk antrian waiter, status
  `WAITING`, panggil `schedule()`. `mutex_unlock`: bangunkan waiter pertama (`READY`) dan
  serahkan kepemilikan. Bagian dalam mutex dilindungi `cli`/`sti`.
- Demo race: counter `volatile int`, tiap thread melakukan `N` kali
  `tmp = counter; (jeda kecil); counter = tmp + 1;` (read-modify-write **non-atomik**).
  Setel `N`, jeda, atau quantum agar lost update **terlihat konsisten di setiap run**.
  Catat parameter akhir di `docs/CATATAN_TEKNIS.md`.
- Demo sync: kode identik, bagian kritis dibungkus `mutex_lock/unlock`.

**Perintah:** `race` (tanpa mutex), `mutex-test` (dengan mutex).

**Format output wajib (contoh):**
```
[race]  Expected=200000 Actual=1xxxxx -> RACE CONDITION TERJADI
[mutex] Expected=200000 Actual=200000 -> KONSISTEN
```

**DoD:**
- [ ] `race`: Actual **< Expected** di setiap run (minimal 3 run, semua log disimpan).
- [ ] `mutex-test`: Actual **== Expected** di setiap run (minimal 3 run).

---

## 5.5 Deadlock (Fase 5)

**Wajib:** dua thread memakai dua mutex secara **berlawanan** sehingga keduanya terblokir;
lalu tunjukkan/jelaskan solusi (mis. lock ordering).

**Rancangan:**
- `deadlock`: thread-1 lock `A` lalu `B`; thread-2 lock `B` lalu `A`; jeda kecil
  (`thread_sleep`) di antara dua lock agar deadlock pasti terjadi.
- Deteksi sederhana saat `mutex_lock` akan memblokir: telusuri rantai
  `thread -> mutex yang ditunggu -> owner -> ...`; bila kembali ke thread awal, cetak
  `DEADLOCK TERDETEKSI` beserta siklusnya. `ps` memperlihatkan kedua thread `WAITING`.
- Setelah demonstrasi, **bersihkan** agar OS tetap bisa dipakai: hentikan kedua thread dan
  lepaskan mutex (hanya untuk demo, bukan fitur recovery umum).
- `deadlock-fix`: skenario sama, tetapi kedua thread mengambil mutex dengan urutan `id`
  yang sama (A dulu, baru B). Hasil: keduanya selesai (`TERMINATED`).

**Perintah:** `deadlock`, `deadlock-fix`.

**DoD:**
- [ ] `deadlock`: log menampilkan kedua thread `WAITING` dan pesan deteksi siklus.
- [ ] Setelah demo, shell tetap hidup dan perintah lain tetap berjalan.
- [ ] `deadlock-fix`: kedua thread selesai tanpa terblokir.

---

## 5.7 Virtual File System Sederhana (Fase 6)

**Wajib:** sistem berkas berbasis RAMDisk atau setara. Uji: **CRUD** pada berkas teks.

**Rancangan:**
- API tipis `vfs_create`, `vfs_read`, `vfs_write`, `vfs_delete`, `vfs_list` di atas satu
  backend RAMDisk. Tanpa mount point.
- Tabel inode statis (mis. 32 entri), nama maksimal 31 karakter, namespace datar.
- Data file dari `kmalloc`. Saat `write`: alokasi baru + salin + `kfree` yang lama. Saat
  `delete`: data dibebaskan (terlihat di `meminfo`).
- Metadata: `name`, `size`, `data`, `owner_uid`, `mode` (dipakai komponen 5.8).

**Perintah:**

| CRUD | Perintah |
|---|---|
| Create | `create a.txt` |
| Read | `cat a.txt` |
| Update | `write a.txt halo dunia` (menimpa isi) |
| Delete | `rm a.txt` |
| (daftar) | `ls` |

**DoD:**
- [ ] Siklus create, write, cat, write ulang (update), cat, rm, ls tampil di log.
- [ ] Error file tidak ada, nama duplikat, tabel penuh, dan OOM saat write menghasilkan
  pesan jelas, bukan crash.

---

## 5.8 Proteksi dan Hak Akses (Fase 7)

**Wajib:** satu mekanisme: **kontrol hak akses sederhana** (dipilih; user/kernel mode tidak
dibuat). Uji: akses sah berhasil, akses terlarang ditolak.

**Rancangan:**
- Dua user tetap: `root` (uid 0) dan `user` (uid 1000), tanpa password. User aktif disimpan
  di state shell; default saat boot adalah `root`. Prompt menampilkan user aktif.
- Mode file = dua digit `[owner][others]`, tiap digit jumlah `r=4` + `w=2` (bit `x` tidak
  dipakai). Contoh `62`: owner rw, others w. File baru: owner = uid aktif, mode `64`.
- Cek di lapisan VFS: `read` butuh bit r; `write` dan `delete` butuh bit w; `root` melewati
  semua cek; hanya owner atau `root` boleh `chmod`.
- Pesan penolakan seragam: `Permission denied: <file> (uid=<n>, perlu <r|w>)`.
- `ls` menampilkan owner dan mode.

**Perintah:** `whoami`, `su <root|user>`, `chmod <file> <mode>`.

**Skenario uji wajib:**
1. Sebagai `root`: `create secret.txt`, `write secret.txt rahasia`, `chmod secret.txt 60`.
2. `su user`: `cat secret.txt` **ditolak**; `write secret.txt x` **ditolak**; `rm secret.txt` **ditolak**.
3. Sebagai `user`: `create milikku.txt`, `write`, `cat` **berhasil** (file miliknya sendiri).
4. `su root`: `cat secret.txt` **berhasil**.

**DoD:**
- [ ] Semua skenario di atas terbukti di log (minimal satu akses sah dan satu akses ditolak).
- [ ] Penolakan tidak merusak isi file.

---

## 3. Otomatisasi uji dan bukti (Fase 8)

`tests/run_tests.py` (Python, tanpa dependensi berat):
- Jalankan `qemu-system-i386 -cdrom <iso> -m 64M -serial stdio -display none` (atau socket).
- Kirim perintah lewat serial, tunggu prompt `> `, simpan output per komponen ke
  `docs/evidence/<komponen>.log`.
- Pakai timeout. Jika OS crash atau menggantung, tandai gagal dan jangan ikut menggantung.
- `race` dan `mutex-test` dijalankan minimal 3 kali, semua log disimpan.
- Ringkasan akhir: tabel komponen dengan status LULUS/GAGAL.

Lulus bila seluruh skenario DoD terpenuhi pada **3 run berturut-turut**.

## 4. Isi dokumen yang dihasilkan agent (Fase 9)

**`README.md`:** prasyarat dan versi, perintah build/run, cara menjalankan di Windows (pasang QEMU for
Windows, jalankan `run-windows.bat`), tabel perintah CLI, skrip demo
berurutan (perintah + hasil yang diharapkan) yang mencakup seluruh 8 komponen.

**`docs/AI_USAGE.md`:**
- Tabel: tanggal/fase, bagian yang dibantu AI, agent/model yang dipakai, ringkasan instruksi.
- Daftar kode/referensi pihak ketiga: GRUB, QEMU, GCC, serta setiap snippet dari
  OSDev Wiki/buku/repo lain (sumber, URL, file tujuan, lisensi bila ada).

**`docs/CATATAN_TEKNIS.md`:** per fase: keputusan desain, parameter uji akhir, kendala dan
perbaikan, ide pengembangan yang sengaja tidak dikerjakan. Bahan mentah laporan untuk manusia.

## 6. Checklist audit akhir

Laporkan ke user sebagai tabel: komponen, status, bukti (nama file log).

**Ketentuan umum**
- [ ] Kernel berjalan di QEMU (bukan aplikasi simulasi di atas Linux/Windows)
- [ ] Bahasa C (tanpa file assembly terpisah); penggunaan AI tercatat di `AI_USAGE.md`
- [ ] Shell internal bernama unik + logo ASCII saat booting
- [ ] Kode berkomentar jelas sehingga tiap bagian bisa dijelaskan

**Ketentuan minimum**
- [ ] 1. Bootloader, kernel, CLI; keyboard/serial; minimal 3 perintah buatan
- [ ] 2. Struktur thread + status; minimal 2 thread berbeda; 5 status terlihat
- [ ] 3. Round Robin preemptive dengan context switch nyata
- [ ] 4. Mutex; `race` < expected, `mutex-test` == expected (minimal 3 run)
- [ ] 5. Deadlock dua mutex berlawanan terlihat; solusi lock ordering didemokan
- [ ] 6. kmalloc/kfree; used/free berubah; OOM aman tanpa crash
- [ ] 7. VFS RAMDisk: Create, Read, Update, Delete
- [ ] 8. Hak akses: akses sah berhasil, akses terlarang ditolak

**Dokumen dan kebersihan**
- [ ] `docs/evidence/` berisi log run nyata yang lulus 3x berturut-turut
- [ ] README memuat build, run (Linux/WSL dan Windows), dan skrip demo
- [ ] `dist/os.iso` dan `run-windows.bat` tersedia dan sesuai bagian 1b
- [ ] Tidak ada fitur dari daftar Out of scope (`AGENTS.md` bagian 3) di dalam kode
