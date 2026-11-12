# S-OS: Struktur File dan Flow

Dokumen ini menjelaskan (1) struktur folder S-OS saat ini, (2) struktur target setelah
fitur ditambahkan, (3) daftar berkas baru dan berkas yang diubah beserta pemiliknya,
(4) syscall baru, dan (5) flow kerja setiap fitur.

Legenda: **[bawaan]** dari xv6 tanpa perubahan, **[ubah]** berkas xv6 yang diedit,
**[baru]** berkas buatan kelompok, **[hapus?]** tidak dipakai dan boleh dibuang.

> Nama berkas di bagian 1 diambil dari isi `S-OS.zip`. Bagian 2 dan seterusnya adalah
> **rencana**; nama fungsi dapat disesuaikan saat implementasi.

---

## 1. Struktur saat ini

```
S-OS/
├── Makefile                 [ubah] VPATH = kernel boot user, build ke build/
├── LICENSE                  [bawaan] lisensi xv6, jangan dihapus
├── README                   [ubah] ringkasan SOS + dokumentasi xv6
├── .gitignore               [bawaan]
├── boot/
│   ├── bootasm.S            [bawaan] real mode -> protected mode
│   ├── bootmain.c           [bawaan] memuat kernel ELF dari disk ke RAM
│   ├── entry.S              [bawaan] aktifkan paging, set stack kernel
│   ├── entryother.S         [bawaan] startup CPU tambahan (SMP)
│   ├── initcode.S           [bawaan] proses pertama: exec("/init")
│   ├── swtch.S              [bawaan] context switch
│   └── trapasm.S            [bawaan] alltraps / trapret
├── kernel/
│   ├── main.c               [bawaan] urutan inisialisasi kernel
│   ├── proc.c               [bawaan] tabel proses, scheduler, sleep/wakeup
│   ├── trap.c               [bawaan] penanganan trap, timer, syscall, page fault
│   ├── syscall.c            [bawaan] tabel dispatch syscall
│   ├── sysproc.c            [bawaan] syscall proses (fork, sbrk, sleep, ...)
│   ├── sysfile.c            [bawaan] syscall berkas (open, read, write, ...)
│   ├── kalloc.c             [bawaan] alokator halaman fisik (freelist)
│   ├── vm.c                 [bawaan] page table, user/kernel memory
│   ├── exec.c               [bawaan] memuat program ELF
│   ├── spinlock.c           [bawaan] spinlock
│   ├── sleeplock.c          [bawaan] sleeplock
│   ├── fs.c, file.c, log.c, bio.c, ide.c, memide.c, pipe.c   [bawaan] filesystem dan disk
│   ├── console.c, kbd.c, uart.c                              [bawaan] I/O konsol
│   ├── lapic.c, ioapic.c, picirq.c, mp.c                     [bawaan] interrupt controller, SMP
│   ├── string.c             [bawaan]
│   └── kernel.ld            [bawaan] linker script
├── include/                 [bawaan] types.h, defs.h, proc.h, syscall.h, user.h, ...
├── user/
│   ├── init.c               [ubah] logo "SOS" dan menu 1/2/3
│   ├── sh.c                 [bawaan] shell
│   ├── ulib.c, umalloc.c, printf.c, usys.S                   [bawaan] pustaka user
│   └── cat, echo, grep, kill, ln, ls, mkdir, rm, wc,
│       stressfs, usertests, forktest, zombie (.c)            [bawaan] perintah dan tes xv6
├── tools/
│   ├── mkfs.c               [bawaan] membuat fs.img
│   ├── vectors.pl           [bawaan] membuat vectors.S
│   └── sign.pl              [bawaan] menandatangani boot sector
└── runoff*, TRICKS, Notes, BUGS, sleep1.p, spinp, cuth, show1, pr.pl,
    printpcs, dot-bochsrc, gdbutil, toc.hdr, toc.ftr, runoff.list,
    runoff.spec, .dir-locals.el, .cvsignore                   [hapus?] alat cetak/debug xv6
```

Catatan: fitur yang diminta PDF sudah punya fondasi di xv6, tetapi **belum ada
syscall maupun program uji baru** (syscall saat ini hanya sampai nomor 21).

---

## 2. Struktur target

Berkas baru ditandai `+`, berkas yang diubah ditandai `*`.

```
S-OS/
├── Makefile                 *  tambah umutex.o di OBJS; program baru di UPROGS
├── README.md                +  ikhtisar proyek (lihat README.md)
├── STRUKTUR_FILE.md         +  dokumen ini
├── .gitignore               *  tambah build/, *.o, xv6.img, fs.img, .gdbinit
├── boot/                       (tidak berubah)
├── kernel/
│   ├── proc.c               *  counter switches, procinfo(), log transisi (opsional)
│   ├── kalloc.c             *  kmeminfo(): hitung total dan halaman bebas
│   ├── umutex.c             +  tabel mutex kernel dan counter bersama
│   ├── sysproc.c            *  sys_meminfo, sys_psinfo, sys_mutex_*, sys_counter_*, sys_trace
│   ├── syscall.c            *  daftarkan syscall baru
│   └── trap.c               *  (opsional) pesan trace saat timer
├── include/
│   ├── syscall.h            *  SYS_meminfo ... SYS_trace (nomor 22-28)
│   ├── proc.h               *  tambah field `uint switches`
│   ├── pinfo.h              +  struct pinfo untuk psinfo
│   ├── defs.h               *  prototipe kmeminfo, procinfo, mutex_*, counter_*
│   └── user.h               *  prototipe syscall untuk program user
├── user/
│   ├── usys.S               *  SYSCALL(meminfo) ... SYSCALL(trace)
│   ├── sh.c                 *  prompt "$ " menjadi "SOS> "
│   ├── init.c               *  daftar perintah baru di menu bantuan
│   ├── about.c              +  identitas S-OS dan anggota
│   ├── help.c               +  daftar perintah
│   ├── ps.c                 +  tabel proses dengan status PDF
│   ├── tasks.c              +  dua tugas berbeda + tampilan status
│   ├── race.c               +  demo race condition (nosync / sync)
│   ├── deadlock.c           +  demo deadlock (demo / fix)
│   ├── meminfo.c            +  statistik memori
│   ├── memtest.c            +  alokasi, pelepasan, dan uji OOM
│   ├── fsdemo.c             +  demo CRUD berkas
│   └── prot.c               +  demo proteksi user/kernel
└── tools/                      (tidak berubah)
```

---

## 3. Berkas baru dan berubah per pemilik

| Pemilik | Ketentuan | Berkas baru | Berkas diubah |
|---|---|---|---|
| A | 1, 6 | `user/about.c`, `user/help.c`, `user/meminfo.c`, `user/memtest.c` | `user/sh.c`, `user/init.c`, `kernel/kalloc.c`, `Makefile`, `README.md` |
| B | 2, 3 | `include/pinfo.h`, `user/ps.c`, `user/tasks.c` | `kernel/proc.c`, `include/proc.h`, `kernel/sysproc.c` |
| C | 4, 5 | `kernel/umutex.c`, `user/race.c`, `user/deadlock.c` | `kernel/sysproc.c`, `Makefile` (OBJS) |
| D | 7, 8 | `user/fsdemo.c`, `user/prot.c` | `include/defs.h` bila perlu |
| Bersama | semua | | `include/syscall.h`, `kernel/syscall.c`, `user/usys.S`, `include/user.h`, `Makefile` (UPROGS) |

Berkas bersama (`syscall.h`, `syscall.c`, `usys.S`, `user.h`, `Makefile`) paling rawan
konflik. Satu orang (A) memegang nomor syscall, dan perubahan di berkas ini digabung
lewat pull request yang kecil dan cepat.

---

## 4. Syscall baru

| No. | Nama | Argumen | Mengembalikan | Dipakai oleh |
|---|---|---|---|---|
| 22 | `meminfo` | `int *total, int *free` | 0 | `meminfo`, `memtest` |
| 23 | `psinfo` | `struct pinfo *buf, int max` | jumlah proses | `ps`, `tasks`, `deadlock` |
| 24 | `mutex_lock` | `int id` (0..7) | 0, atau -1 jika proses di-kill saat menunggu | `race`, `deadlock` |
| 25 | `mutex_unlock` | `int id` | 0 | `race`, `deadlock` |
| 26 | `counter_get` | - | nilai counter bersama | `race` |
| 27 | `counter_set` | `int v` | 0 | `race` |
| 28 | `trace` | `int on` | 0 | opsional: log transisi status dan context switch |

`struct pinfo` (di `include/pinfo.h`):

```c
struct pinfo {
  int  pid;
  char name[16];
  int  state;      // 0=NEW 1=READY 2=RUNNING 3=WAITING 4=TERMINATED
  uint switches;   // berapa kali dijadwalkan
};
```

### Checklist menambah satu syscall

1. `include/syscall.h`: tambah `#define SYS_xxx N`.
2. `kernel/syscall.c`: tambah `extern int sys_xxx(void);` dan entri `[SYS_xxx] sys_xxx,`.
3. `user/usys.S`: tambah `SYSCALL(xxx)`.
4. `include/user.h`: tambah prototipe `int xxx(...);`.
5. `kernel/sysproc.c`: tulis `sys_xxx()`; ambil argumen dengan `argint`/`argptr`.
6. Fungsi kernel pendukung (mis. di `proc.c`) dan prototipenya di `include/defs.h`.
7. Program user baru: tambah `_nama\` di `UPROGS` pada `Makefile`.

---

## 5. Flow

### 5.1 Booting sampai shell

```mermaid
flowchart TD
  A["BIOS memuat sektor boot"] --> B["bootasm.S: real mode ke protected mode"]
  B --> C["bootmain.c: baca kernel ELF dari disk ke RAM"]
  C --> D["entry.S: aktifkan paging, set stack"]
  D --> E["main.c: kinit, kvmalloc, seginit, trap, ide, userinit"]
  E --> F["userinit: proses pertama initcode lalu exec /init"]
  F --> G["user/init.c: tampil logo S-OS dan menu"]
  G -->|pilih 1| H["fork lalu exec sh"]
  H --> I["sh.c: prompt SOS dan jalankan perintah"]
  I -->|exit| G
```

Titik kerja kelompok: logo dan menu di `init.c`, prompt di `sh.c` (fungsi `getcmd`).

### 5.2 Jalur syscall (berlaku untuk semua fitur baru)

```mermaid
sequenceDiagram
  participant U as Program user
  participant L as usys.S
  participant T as trap.c
  participant S as syscall.c
  participant K as sysproc.c dan fungsi kernel
  U->>L: panggil meminfo(&t, &f)
  L->>T: int 64, nomor syscall di eax
  T->>S: syscall()
  S->>K: sys_meminfo()
  K-->>S: nilai kembali
  S-->>U: iret ke user mode
```

### 5.3 Scheduler preemptive (ketentuan 3)

```mermaid
flowchart TD
  A["Timer tick (IRQ0, lapic)"] --> B["trap.c: case T_IRQ0 + IRQ_TIMER"]
  B --> C{"proses user sedang RUNNING?"}
  C -->|ya| D["yield: RUNNING menjadi RUNNABLE"]
  D --> E["sched: swtch ke context scheduler"]
  E --> F["scheduler: cari RUNNABLE berikutnya (Round Robin)"]
  F --> G["RUNNING, switches++, swtch ke proses itu"]
  C -->|tidak| H["kembali tanpa pindah"]
```

Yang ditambahkan: `p->switches++` di `scheduler()` agar jumlah pergantian terlihat di `ps`
tanpa mencetak dari dalam scheduler. Log berurutan (dari proses X ke Y) opsional,
hanya aktif jika `trace(1)` dipanggil.

### 5.4 Pemetaan status proses (ketentuan 2)

| Status xv6 | Status PDF | Keterangan |
|---|---|---|
| `EMBRYO` | New | Sesaat di `allocproc`; sulit teramati dari user, tampilkan lewat log `trace` |
| `RUNNABLE` | Ready | Menunggu giliran CPU |
| `RUNNING` | Running | Sedang memakai CPU |
| `SLEEPING` | Waiting | Menunggu mutex, `sleep()`, atau I/O |
| `ZOMBIE` | Terminated | Sudah `exit`, menunggu `wait` dari induk |
| `UNUSED` | (slot kosong) | Tidak ditampilkan |

### 5.5 `ps` dan `tasks` (ketentuan 2 dan 3)

```mermaid
flowchart LR
  A["ps.c"] -->|psinfo| B["sys_psinfo"]
  B --> C["proc.c: procinfo"]
  C --> D["kunci ptable, salin pid, nama, state, switches"]
  D --> E["lepas kunci, kembalikan jumlah"]
  E --> A
```

`tasks.c`: induk memanggil `fork` dua kali. Anak A mencetak huruf `A` berulang dengan
`sleep` kecil (sering WAITING). Anak B melakukan hitungan intensif (sering RUNNING/READY).
Induk memanggil `psinfo` berkala dan mencetak tabelnya, lalu `wait` hingga keduanya
selesai (TERMINATED). Dengan `CPUS=1`, kolom `switches` bertambah kedua proses meski tidak
ada yang memanggil `yield`; itu bukti preemption oleh timer.

### 5.6 Memori: `meminfo`, `memtest` (ketentuan 6)

```mermaid
flowchart TD
  A["memtest: sbrk(+N halaman)"] --> B["growproc, allocuvm"]
  B --> C["kalloc: ambil halaman dari freelist"]
  C --> D["meminfo: free turun, terpakai naik"]
  D --> E["memtest: sbrk(-N)"]
  E --> F["deallocuvm, kfree: halaman kembali ke freelist"]
  F --> G["meminfo: kembali ke nilai semula"]
```

- `kmeminfo()` di `kalloc.c`: `total` dihitung saat `kinit`, `free` dengan menelusuri
  `kmem.freelist` (dengan kunci jika `use_lock`).
- Uji OOM (`memtest oom`): `sbrk` berulang sampai mengembalikan -1. `kalloc` mengembalikan 0,
  `allocuvm` membatalkan dan mengembalikan 0, `sbrk` -1, proses mencetak pesan dan keluar.
  Kernel dan shell tetap hidup. Setelah proses keluar, `meminfo` memperlihatkan memori kembali.
- Catatan: batas fisik xv6 adalah `PHYSTOP` (224 MB), jadi uji OOM mengisi sekitar itu.

### 5.7 Race condition dan mutex (ketentuan 4)

Kernel menyediakan tabel mutex (`umutex.c`) dan satu counter bersama. Mutex memakai
`sleep`/`wakeup`, sehingga proses yang menunggu berstatus SLEEPING (Waiting).

```c
// kernel/umutex.c (rencana)
struct { struct spinlock lk; int locked; int owner; } mtx[8];
// mutex_lock: acquire(&m->lk); while(m->locked){ if(proc->killed) {release; return -1;}
//             sleep(m, &m->lk); } m->locked = 1; release(&m->lk);
// mutex_unlock: acquire; locked = 0; wakeup(m); release
```

```mermaid
flowchart TD
  A["race.c: counter_set(0), fork dua anak"] --> B["tiap anak ulangi N kali"]
  B --> C{"mode?"}
  C -->|nosync| D["v = counter_get(); jeda singkat; counter_set(v+1)"]
  C -->|sync| E["mutex_lock(0); v = counter_get(); jeda; counter_set(v+1); mutex_unlock(0)"]
  D --> F["induk wait keduanya"]
  E --> F
  F --> G["cetak hasil dan nilai harapan 2N"]
```

Hasil yang dicari: nosync kurang dari 2N (update hilang karena proses lain berjalan di antara
`get` dan `set`); sync tepat 2N. Jika race tidak muncul, perbesar N atau panjangkan jeda
(loop kosong) di antara `get` dan `set`, dan jalankan dengan `CPUS=2` agar benar-benar paralel.

Catatan: ini counter di kernel yang dibagi dua proses. xv6 tidak punya thread dalam satu
ruang alamat. Jika dosen mensyaratkan thread sungguhan, tambahkan syscall `clone`
(proses yang berbagi page table) sebagai pengembangan lanjut.

### 5.8 Deadlock dan pencegahannya (ketentuan 5)

```mermaid
sequenceDiagram
  participant P as Induk (deadlock.c)
  participant A as Anak 1
  participant B as Anak 2
  participant M as Mutex 0 dan 1
  P->>A: fork
  P->>B: fork
  A->>M: lock(0) berhasil
  B->>M: lock(1) berhasil
  A->>M: sleep sebentar, lock(1) menunggu (WAITING)
  B->>M: sleep sebentar, lock(0) menunggu (WAITING)
  P->>P: sleep, panggil psinfo
  Note over A,B: keduanya SLEEPING selamanya (circular wait)
  P->>A: kill
  P->>B: kill
  P->>P: wait, cetak penjelasan
```

- `deadlock demo`: Anak 1 mengunci 0 lalu 1; Anak 2 mengunci 1 lalu 0. Induk menunggu
  sebentar, mencetak `psinfo` (keduanya Waiting), lalu `kill` keduanya agar shell kembali.
  `mutex_lock` harus mengecek `proc->killed` supaya anak yang sedang menunggu bisa dihentikan.
- `deadlock fix`: kedua anak mengunci 0 lalu 1 (urutan sama). Anak 2 menunggu di mutex 0
  sampai Anak 1 selesai, jadi tidak ada circular wait dan keduanya TERMINATED.
- Penjelasan untuk laporan: empat kondisi deadlock (mutual exclusion, hold and wait,
  no preemption, circular wait); solusi di sini mematahkan circular wait.

### 5.9 CRUD berkas (ketentuan 7)

```mermaid
flowchart TD
  A["fsdemo.c"] --> B["Create: open O_CREATE+O_WRONLY, write, close"]
  B --> C["Read: open O_RDONLY, read, cetak isi"]
  C --> D["Update: open O_WRONLY, tulis ulang dari awal, baca lagi"]
  D --> E["Delete: unlink"]
  E --> F["open lagi gagal, cetak: berkas tidak ada"]
```

Jalur di kernel: `sys_open` -> `namei`/`create` -> `fs.c` (`readi`/`writei`) -> `log.c`
(transaksi) -> `bio.c` (buffer cache) -> `ide.c` (disk). xv6 tidak punya `O_TRUNC`; untuk
update yang memperpendek isi, gunakan `unlink` lalu buat ulang, atau tulis isi dengan
panjang yang sama. Perintah manual yang setara: `echo teks > f`, `cat f`, `rm f`, `ls`.

### 5.10 Proteksi (ketentuan 8)

```mermaid
flowchart TD
  A["prot.c"] --> B["Akses sah: tulis buffer milik sendiri, baca berkas -> DIIZINKAN"]
  A --> C["Akses terlarang 1: anak menulis ke 0x80000000 (KERNBASE)"]
  C --> D["CPU: page fault, trap 14 dari user mode"]
  D --> E["trap.c: cetak 'pid N prot: trap 14 ... --kill proc', killed = 1"]
  E --> F["induk wait: anak dihentikan -> DITOLAK, kernel aman"]
  A --> G["Akses terlarang 2: read(fd, 0x80000000, 10) lewat syscall"]
  G --> H["argptr menolak alamat di luar ruang user -> return -1 -> DITOLAK"]
```

Penjelasan untuk laporan: halaman kernel di atas `KERNBASE` tidak ditandai bisa diakses
dari user mode (bit `PTE_U` tidak diset), sehingga akses dari ring 3 memicu page fault dan
kernel menghentikan proses. Syscall memeriksa argumen pointer sebelum dipakai.

---

## 6. Urutan implementasi dan ketergantungan

| Tahap | Pekerjaan | Pemilik | Bergantung pada |
|---|---|---|---|
| 0 | Clone xv6, build di WSL, repositori, `.gitignore` | A | - |
| 1 | Nomor syscall 22-28 dan kerangka kosong (stub) di semua berkas bersama | A | 0 |
| 2 | Identitas S-OS: prompt, `about`, `help` | A | 0 |
| 3 | `ps`, `switches`, `tasks` | B | 1 |
| 4 | `meminfo`, `memtest`, uji OOM | A | 1 |
| 5 | `umutex.c`, `race`, `deadlock` | C | 1, 3 (butuh dua proses yang dapat bergantian) |
| 6 | `fsdemo`, `prot` | D | 1 |
| 7 | Uji T1-T9 dua kali, tangkapan layar dan log | semua, D menggabungkan | 2-6 |
| 8 | Laporan Bab I-IV dan lampiran | sesuai pembagian | 7 |

Tahap 1 sengaja dikerjakan lebih dulu agar anggota lain tidak berebut mengedit
`syscall.h`, `syscall.c`, `usys.S`, `user.h`, dan `Makefile`.

---

## 7. Risiko teknis yang perlu dicek

- **Build di GCC baru:** xv6 x86 lama kadang butuh penyesuaian flag (`-fno-pie`,
  `-fno-stack-protector`, `-Wno-...`). Catat setiap perubahan Makefile.
- **Race tidak muncul:** hasil kadang selalu benar. Atasi dengan N besar, jeda di antara
  `get` dan `set`, dan `CPUS=2`.
- **Status New sulit terlihat:** `EMBRYO` hanya sesaat. Tampilkan lewat log `trace`.
- **Deadlock membuat shell menggantung:** pastikan induk selalu `kill` anak dan
  `mutex_lock` mengecek `killed`.
- **OOM memakan waktu:** mengisi hingga `PHYSTOP`; jalankan setelah demo lain.
- **QEMU di WSL tanpa jendela:** gunakan `make qemu-nox`.

## Catatan implementasi bagian C: mutex, race condition, dan deadlock

- `kernel/umutex.c`: delapan mutex yang tidur saat ditunggu, melacak PID pemilik,
  melepas mutex yang tertinggal saat proses keluar, dan menyediakan counter bersama
  untuk demo race.
- `include/syscall.h`, `include/defs.h`, `kernel/main.c`, `kernel/proc.c`,
  `kernel/syscall.c`, `kernel/sysproc.c`, `user/usys.S`: inisialisasi, cleanup,
  dan syscall mutex/counter. Nomor 22 (`shutdown`) tetap dipertahankan; fitur baru
  memakai nomor 24-27.
- `user/race.c`: membandingkan pembaruan counter tanpa mutex dan dengan mutex.
- `user/deadlock.c`: membentuk circular wait yang dibersihkan setelah demo, serta
  menunjukkan pencegahan deadlock dengan urutan penguncian konsisten.
- `Makefile`: menambahkan object kernel dan dua program user ke image filesystem.

Build dan uji runtime masih perlu dijalankan di lingkungan yang memiliki toolchain
xv6 x86 dan QEMU.
