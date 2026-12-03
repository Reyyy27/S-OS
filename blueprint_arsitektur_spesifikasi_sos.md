# Blueprint Arsitektur & Spesifikasi Teknis: SOS
**Sistem Operasi Mini Berbasis CLI untuk Manajemen Kasir & Inventaris Minimarket**

---

## 1. Gambaran Umum Sistem
**SOS** adalah kernel sistem operasi 32-bit *bare-metal* (arsitektur x86 Multiboot) yang dirancang untuk dijalankan secara langsung di atas mesin virtual **QEMU** tanpa bergantung pada sistem operasi host (Windows/Linux). Tema **Sistem Kasir & Inventaris Minimarket** dipilih untuk memvisualisasikan konsep abstrak sistem operasi—seperti *multithreading*, *race condition*, *deadlock*, alokasi memori dinamis, dan sistem berkas—ke dalam skenario operasional transaksi yang nyata dan mudah diuji.

### Spesifikasi Lingkungan & Toolchain
* **Arsitektur Target:** x86 32-bit (`i386`, Protected Mode)
* **Bootloader:** Multiboot Specification v1 (dieksekusi langsung oleh QEMU via flag `-kernel`)
* **Bahasa Pemrograman:** C (Freestanding, `-ffreestanding -nostdlib`) & x86 Assembly (NASM)
* **Emulator Pengujian:** QEMU (`qemu-system-i386`) di lingkungan WSL2 Ubuntu

---

## 2. Diagram Arsitektur SOS

```text
+-------------------------------------------------------------------------+
|                        ANTARMUKA PENGGUNA (CLI SHELL)                   |
|   Perintah: katalog, cari, beli, tambah, hapus, login, vfs_*, test_*    |
+-------------------------------------------------------------------------+
        |                     |                     |                |
        v                     v                     v                v
+---------------+   +-------------------+   +---------------+   +---------+
|  Auth & Role  |   |   Modul Kasir &   |   |  VFS RAMDisk  |   | Uji OS  |
| (Kasir/Mgr)   |   | Inventaris Barang |   | (CRUD File)   |   | (Demo)  |
+---------------+   +-------------------+   +---------------+   +---------+
        |                     |                     |                |
        +---------------------+---------------------+----------------+
                                      |
                                      v
+-------------------------------------------------------------------------+
|                           KERNEL CORE SUBSYSTEMS                        |
|  +-----------------------+  +-------------------+  +-----------------+  |
|  |  Preemptive Scheduler |  |   Sinkronisasi    |  | Memory Manager  |  |
|  | (Round-Robin + TCB)   |  |  (Mutex & Queue)  |  | (kmalloc/kfree) |  |
|  +-----------------------+  +-------------------+  +-----------------+  |
+-------------------------------------------------------------------------+
                                      |
                                      v
+-------------------------------------------------------------------------+
|                    HARDWARE ABSTRACTION & DRIVERS (HAL)                 |
|    VGA Text Buffer (0xB8000) | PS/2 Keyboard (0x60) | PIT Timer (IRQ0)  |
+-------------------------------------------------------------------------+
```

---

## 3. Struktur Modul & Kode Sumber

| Nama File | Tanggung Jawab Utama |
| :--- | :--- |
| `boot.asm` | Header Multiboot, inisialisasi *kernel stack* (16 KB), pemuatan IDT (`lidt`), serta *context switching* level register (`pusha`/`popa` + `iret`) pada `irq0_stub` dan `isr80_stub`. |
| `linker.ld` | Mengatur tata letak segmen memori (`.multiboot`, `.text`, `.rodata`, `.data`, `.bss`) agar kernel dimuat pada alamat fisik `0x100000` (1 MB). |
| `mart.h` | Pusat deklarasi konstanta, struktur data inti (`Barang`, `TCB`, `Mutex`, `UserRole`), dan antarmuka fungsi antar-modul. |
| `kernel.c` | Fungsi `kernel_main()`, inisialisasi seluruh subsistem, tampilan logo ASCII **SOS**, serta *parser* dan eksekutor perintah CLI. |
| `utils.c` | Driver layar VGA Text-Mode ($80 \times 25$), driver input keyboard PS/2 *polling*, dan fungsi manipulasi string standar. |
| `memory.c` | Pengelola *Kernel Heap* (64 KB) menggunakan algoritma *First-Fit Free-List* dengan fitur pemecahan blok (*splitting*) dan penggabungan blok bebas (*coalescing*). |
| `vfs.c` | Sistem berkas virtual berbasis memori (*RAMDisk*) dengan kapasitas 16 file yang mendukung operasi CRUD lengkap. |
| `sched_sync.c` | Pengaturan IDT & PIC, timer PIT 100 Hz, manajemen siklus hidup thread, penjadwal *Round-Robin*, implementasi *Mutex*, serta skenario uji *Race Condition* & *Deadlock*. |
| `mart.c` | Logika bisnis katalog minimarket (*Singly Linked List*), transaksi kasir, pencarian barang, dan validasi hak akses pengguna. |

---

## 4. Pemetaan 8 Ketentuan Minimum Tugas Besar

| No | Ketentuan Minimum | Implementasi Teknis di SOS | Perintah Pengujian CLI |
| :--- | :--- | :--- | :--- |
| **1** | **Bootstrapping & CLI Kernel** | Booting Multiboot di QEMU menampilkan banner ASCII **SOS** dan menerima input keyboard PS/2 ke dalam shell internal. | `help`, `katalog`, `cari <kata>`, `beli <id> <qty>` |
| **2** | **Pengelolaan Proses & Thread** | Satu sistem `TCB` dengan stack privat 4 KB, TID unik, slot yang dapat digunakan kembali, dan histori status/hasil thread selesai berkapasitas tetap. Operasi katalog minimarket dijalankan sebagai kernel thread berkonteks. | `threads`, `katalog`, `tambah`, `ubah`, `hapus`, `beli` |
| **3** | **Penjadwalan CPU Preemptive** | Timer hardware PIT (100 Hz) memicu `IRQ0`; Round-Robin memakai quantum tetap 3 tick. Jumlah task dan kebutuhan CPU ditentukan saat perintah berjalan (1–7 task, 1–200 tick per task), dan histori giliran berasal dari tick PIT. | `demo_rr 3 5 8 4` (atau pilih menu `14`, lalu isi argumen) |
| **4** | **Sinkronisasi** | Implementasi *Mutex* (`mutex_lock`, `mutex_unlock`) untuk melindungi variabel bersama `shared_stok_promo` dari akses paralel dua thread kasir. | `test_race off` (terjadi *race condition*) vs `test_race on` (data konsisten) |
| **5** | **Deadlock** | Dua thread kasir mengunci `mutex_edc` dan `mutex_printer` secara berlawanan (*circular wait*). Pemulihan menghentikan kedua thread deadlock dan mereset mutex. | `test_deadlock` (cek via `threads`) dan `fix_dl` (solusi) |
| **6** | **Alokator Memori Dinamis** | Fungsi `kmalloc()` dan `kfree()` di atas *kernel heap* 64 KB. Mengembalikan `NULL` secara aman jika kapasitas habis (*Out of Memory*). | `meminfo`, `tambah`, `hapus`, `test_oom` |
| **7** | **Virtual File System (VFS)** | Array struktur `RamFile` di RAM sebagai penyimpanan berkas teks virtual (default: `info_toko.txt` dan `struk.txt`). | `vfs_ls`, `vfs_create`, `vfs_read`, `vfs_update`, `vfs_del` |
| **8** | **Proteksi & Hak Akses** | Pemisahan peran pengguna berbasis *role* (`ROLE_KASIR` vs `ROLE_MANAGER`) yang membatasi akses modifikasi inventaris dan memori. Login manager meminta password `manager123`; input password disamarkan. | `login kasir`, `login manager`, `tambah`, `hapus` |

---

## 5. Desain Struktur Data Utama

### A. Manajemen Inventaris (`Barang`)
Setiap item barang dialokasikan secara dinamis di *kernel heap* menggunakan `kmalloc()` dan dihubungkan sebagai *Singly Linked List*:
```c
typedef struct Barang {
    int id;
    char nama[32];
    int harga;
    int stok;
    struct Barang* next;
} Barang;
```

### B. Thread Control Block (`TCB`) & Sinkronisasi (`Mutex`)
```c
typedef enum {
    THREAD_NEW, THREAD_READY, THREAD_RUNNING, THREAD_WAITING, THREAD_TERMINATED
} ThreadState;

typedef struct {
    int tid;
    char name[24];
    ThreadState state;
    uint32_t esp;
    uint8_t stack[4096];
    bool active;
    const char* wait_reason;
} TCB;

typedef struct {
    volatile int locked;
    int owner_tid;
    const char* name;
} Mutex;
```

### C. Header Blok Memori Dinamis (`BlockHeader`)
```c
typedef struct BlockHeader {
    size_t size;
    bool is_free;
    struct BlockHeader* next;
} BlockHeader;
```

---

## 6. Skenario Demonstrasi & Verifikasi

0. **Verifikasi Histori Time Quantum Round-Robin:**
   * Jalankan `demo_rr 3 5 8 4` untuk membuat tiga task kernel dengan kebutuhan CPU berbeda, atau pilih menu `14` lalu masukkan jumlah task dan kebutuhan tick.
   * Quantum tetap 3 tick PIT (30 ms); jumlah task maksimum 7 dan setiap kebutuhan CPU harus 1–200 tick.
   * Histori menampilkan giliran, waktu CPU aktual, sisa kebutuhan, serta status `TERMINATED`. Ketik `threads` untuk memeriksa TID, status, jenis pekerjaan, tick CPU, dan histori status yang tersimpan.

1. **Verifikasi Hak Akses & Manajemen Memori:**
   * Jalankan `meminfo` untuk mencatat kapasitas memori terpakai awal.
   * Dalam mode default (`kasir`), jalankan `hapus 1` $\rightarrow$ sistem menolak (`[ACCESS DENIED]`).
   * Jalankan `login manager`, masukkan password `manager123`, lalu `tambah Susu_UHT 6000 25` $\rightarrow$ `meminfo` menunjukkan kenaikan memori terpakai.
   * Jalankan `hapus 6` $\rightarrow$ `meminfo` menunjukkan memori kembali dilepaskan (`kfree`).
   * Jalankan `test_oom` $\rightarrow$ sistem mengalokasikan blok 4 KB hingga penuh dan menangkap kondisi *Out of Memory* tanpa *kernel crash*.

2. **Verifikasi VFS (RAMDisk CRUD):**
   * Jalankan `vfs_create promo.txt Diskon_50_Persen` (**Create**).
   * Jalankan `vfs_read promo.txt` (**Read**).
   * Jalankan `vfs_update promo.txt Promo_Berakhir` (**Update**).
   * Jalankan `vfs_del promo.txt` (**Delete**) dan verifikasi dengan `vfs_ls`.

3. **Verifikasi Preemptive Scheduler, Race Condition & Deadlock:**
   * Jalankan `test_race off` $\rightarrow$ stok awal 1000 dipotong 500 oleh dua kasir paralel menghasilkan angka tidak konsisten ($\neq 0$).
   * Jalankan `test_race on` $\rightarrow$ hasil akhir tepat `0`.
   * Jalankan `test_deadlock` lalu ketik `threads` $\rightarrow$ terlihat `Kasir1_DL` dan `Kasir2_DL` berstatus `WAITING` saling menunggu mutex.
   * Jalankan `fix_dl` $\rightarrow$ `Kasir1_DL` dan `Kasir2_DL` dihentikan hingga `TERMINATED`; tidak ada thread kasir baru yang dibuat.
