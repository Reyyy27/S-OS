# SOS - Mini Operating System (Kasir & Inventaris Minimarket)

SOS adalah kernel sistem operasi 32-bit sederhana (x86 Multiboot) yang dirancang untuk memenuhi seluruh 8 ketentuan minimum Tugas Besar Sistem Operasi.

## 1. Persiapan Toolchain di WSL2 Ubuntu
Jalankan perintah berikut sekali saja di terminal Ubuntu WSL2 untuk menginstal compiler, assembler, dan QEMU:

```bash
sudo apt update
sudo apt install -y build-essential nasm qemu-system-x86 gcc-multilib
```

## 2. Cara Build & Menjalankan di QEMU
Masuk ke direktori hasil ekstrak ZIP ini, lalu jalankan:

```bash
make
make run
```
*(Catatan: Jika menggunakan WSL2 tanpa GUI/WSLg untuk tampilan QEMU, jalankan `qemu-system-i386 -kernel sos.bin -display curses` atau aktifkan X11/WSLg).*

## 3. Panduan Pengujian 8 Ketentuan Minimum (Demo ke Dosen)

1. **Bootstrapping & CLI Kernel**
   - Jalankan `make run`. Logo ASCII **SOS** dan pesan `Press any key to enter OS...` muncul. Tekan tombol apa pun untuk masuk; menu `help` ditampilkan otomatis sebelum prompt pertama. Perintah `help` tetap tersedia kapan saja.
   - Jalankan `help`, lalu masukkan nomor pilihan. Pilihan yang membutuhkan data akan bertanya di prompt (misalnya `2` meminta kata kunci dan `3` meminta ID serta jumlah). Perintah lengkap seperti `cari indomie` dan `beli 1 2` juga tetap bisa diketik langsung. Prompt menampilkan penggunaan heap dan RAMDisk setelah setiap perintah.
   - Untuk melihat efek transaksi: jalankan `katalog`, `beli 1 2`, lalu `katalog` lagi. Output transaksi menampilkan stok sebelum/sesudah dan status struk VFS.

2. **Pengelolaan Proses & Thread**
   - Ketik `threads` untuk melihat TID unik, nama, jenis pekerjaan, status, tick CPU, hasil pekerjaan, dan transisi status kernel. Histori `TERMINATED` disimpan dalam ring buffer tetap 16 entri; slot TCB dapat digunakan kembali tanpa mengulang TID.
   - Operasi katalog/pencarian, tambah, ubah, hapus, dan beli dijalankan oleh thread kernel berkonteks pada scheduler utama. Kapasitas user thread maksimum 7 (di luar shell); jika penuh, operasi ditolak dengan pesan jelas dan inventaris tidak diubah. Job memakai konteks TCB berukuran tetap, bukan alokasi heap.

3. **Penjadwalan CPU Preemptive**
   - Menggunakan Programmable Interval Timer (PIT) IRQ0 pada frekuensi 100 Hz yang memicu *context switching* nyata di level register (`pusha`/`popa` + `iret` di `boot.asm`).
   - Jalankan `demo_rr 3 5 8 4` untuk membuat 3 task kernel bernama dinamis dengan kebutuhan CPU 5, 8, dan 4 tick. Jumlah task harus sesuai slot yang tersedia (maksimum 7); setiap beban valid 1–200 tick. Quantum tetap 3 tick dan sisa CPU/histori giliran dicatat langsung dari PIT.

4. **Sinkronisasi (Race Condition vs Mutex)**
   - Ketik `test_race off` -> Dua thread kasir memotong stok 1000 secara paralel **tanpa mutex**. Hasil akhir tidak akan 0 (terbukti terjadi *race condition*).
   - Ketik `test_race on` -> Dua thread kasir memotong stok 1000 **dengan mutex**. Hasil akhir pasti tepat 0 (konsisten).

5. **Deadlock & Penanganannya**
   - Ketik `test_deadlock` -> `Kasir1_DL` mengunci `mutex_edc` lalu menunggu `mutex_printer`, sementara `Kasir2_DL` mengunci `mutex_printer` lalu menunggu `mutex_edc`. Ketik `threads` untuk membuktikan kedua thread terblokir (`WAITING`).
   - Ketik `fix_dl` -> Menghentikan `Kasir1_DL` dan `Kasir2_DL` yang terjebak, mereset mutex, dan menandai kedua thread `TERMINATED`. Tidak ada thread kasir baru yang dibuat.

6. **Alokator Memori Dinamis (`kmalloc` & `kfree`)**
   - Ketik `meminfo` untuk melihat kapasitas awal heap (64 KB).
   - Login sebagai manager dengan `login manager`, lalu masukkan password `manager123` saat diminta (input password tidak ditampilkan). Jalankan `tambah Susu_UHT 6000 30` dan lihat pemakaian heap di prompt (memori terpakai bertambah).
   - Ubah barang dengan `ubah 6 Susu_UHT 6500 25`, lalu hapus dengan `hapus 6` (pemakaian heap berkurang).
   - Ketik `hapus 6` dan cek `meminfo` lagi (memori terpakai berkurang / dilepas).
   - Ketik `test_oom` untuk menguji alokasi berulang sampai penuh dan menangani *Out of Memory* secara aman tanpa crash.

7. **Virtual File System (VFS) Berbasis RAMDisk**
   - Ketik `vfs_ls` untuk melihat daftar file di RAMDisk.
   - Uji CRUD lengkap:
     - **Create:** `vfs_create catatan.txt Stok_aman`
     - **Read:** `vfs_read catatan.txt`
     - **Update:** `vfs_update catatan.txt Stok_menipis`
     - **Delete:** `vfs_del catatan.txt`

8. **Proteksi & Hak Akses**
   - Secara default role adalah `kasir`. Coba ketik `hapus 1` -> Sistem akan menolak dengan pesan `[ACCESS DENIED]`.
   - Ketik `login manager`, masukkan password `manager123`, lalu coba `hapus 1` lagi -> Berhasil dieksekusi.

9. **Keluar dari OS**
   - Ketik `exit` atau pilih menu `15` untuk mematikan SOS dan keluar dari QEMU.
