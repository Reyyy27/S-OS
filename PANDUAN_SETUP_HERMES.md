# Panduan Setup Hermes Agent untuk Tugas Besar Mini-OS

Panduan ini untuk kamu (manusia), bukan untuk agent. Ikuti urutannya dari atas.
Kalau sudah punya Linux, lewati Bagian A langkah 1-2.

Ringkasan alurnya:

1. Siapkan lingkungan Linux dan alat bikin OS (Bagian A)
2. Pasang Hermes Agent dan hubungkan ke model AI (Bagian B)
3. Siapkan folder proyek dan taruh file aturan (Bagian C)
4. Jalankan Hermes dan beri perintah per fase (Bagian D)
5. Cek hasil kerjanya sendiri (Bagian E), dan jalankan di Windows biasa (Bagian F)

---

## Bagian A. Siapkan lingkungan

### Build di Linux, menjalankan boleh di Windows
Proses **membangun** OS (compiler 32-bit + GRUB) paling mudah di Linux, jadi di Windows pakai **WSL2**.
Tetapi **menjalankan** OS-nya bisa langsung di Windows memakai QEMU for Windows (lihat Bagian F).
Jadi anggota kelompok lain atau laptop untuk demo tidak perlu WSL; cukup QEMU dan file ISO.

### Kenapa build di Linux?
Alat untuk membuat OS (GRUB, QEMU, GCC) paling mudah dipasang di Linux. Hermes Agent juga
berjalan di Linux, macOS, dan WSL2. Jadi di Windows, pakai **WSL2** (Linux di dalam Windows),
dan jalankan **semuanya** (Hermes dan proyek) di dalamnya.

### Langkah 1 (khusus Windows): pasang WSL2 + Ubuntu
1. Buka **PowerShell sebagai Administrator** (klik kanan menu Start, pilih Terminal/PowerShell (Admin)).
2. Ketik:
   ```powershell
   wsl --install -d Ubuntu
   ```
3. Restart komputer bila diminta.
4. Buka aplikasi **Ubuntu** dari menu Start. Pertama kali akan diminta membuat
   **username** dan **password** Linux. Catat, password tidak terlihat saat diketik (normal).

### Langkah 2: pasang alat bikin OS
Di terminal Ubuntu, jalankan satu per satu:
```bash
sudo apt update && sudo apt upgrade -y
sudo apt install -y build-essential qemu-system-x86 grub-pc-bin grub-common xorriso mtools gcc-multilib git python3 curl
```

Penjelasan singkat: `build-essential` (compiler C), `qemu-system-x86` (komputer virtual untuk
menjalankan OS), `grub-*`, `xorriso`, `mtools` (membuat file ISO yang bisa di-boot),
`gcc-multilib` (compiler 32-bit).

Cek berhasil atau tidak:
```bash
qemu-system-i386 --version && grub-mkrescue --version && gcc --version
```
Kalau ada yang `command not found`, ulangi `apt install` untuk paket terkait.

Atur identitas git (sekali saja, ganti dengan datamu):
```bash
git config --global user.name "Nama Kamu"
git config --global user.email "emailkamu@contoh.com"
```

---

## Bagian B. Pasang Hermes Agent

### Langkah 3: pasang
Di terminal Ubuntu:
```bash
curl -fsSL https://hermes-agent.nousresearch.com/install.sh | bash
```
Installer memasang Python, Node.js, dan perintah `hermes` secara otomatis.
Setelah selesai, muat ulang shell:
```bash
source ~/.bashrc
```

### Langkah 4: hubungkan ke model AI
```bash
hermes setup
```
Ikuti wizard-nya. Kamu perlu memilih **provider** (penyedia model), misalnya Nous Portal,
OpenRouter, atau OpenAI Codex, atau endpoint sendiri. Beberapa memakai login lewat
browser, sebagian memakai **API key**.

Catatan penting:
- Hermes butuh model dengan konteks **minimal 64.000 token**.
- Membuat kernel itu sulit. Pakai model **terkuat yang kamu punya akses**. Model yang
  lemah biasanya sering macet di bagian assembly dan context switch.
- Biaya mengikuti provider yang kamu pilih. Cek harga sebelum memakai untuk sesi panjang.
- Ganti model kapan saja dengan `hermes model`.

Kalau ada masalah pemasangan: `hermes doctor` (mendiagnosis masalah), `hermes update` (memperbarui).

---

## Bagian C. Siapkan folder proyek

### Langkah 5: buat folder di dalam Linux
Simpan proyek di dalam Linux (`~`), **bukan** di `/mnt/c/...`, karena akses disk Windows dari WSL lambat.
```bash
mkdir -p ~/mini-os/docs
cd ~/mini-os
git init
```

### Langkah 6: salin file aturan
Kamu punya dua file dari saya: `AGENTS.md` dan `docs/SPEC.md`. Salin ke folder proyek:
```bash
# Ganti NAMAKAMU dengan nama user Windows kamu, dan sesuaikan lokasi unduhan
cp /mnt/c/Users/NAMAKAMU/Downloads/AGENTS.md ~/mini-os/AGENTS.md
cp /mnt/c/Users/NAMAKAMU/Downloads/SPEC.md ~/mini-os/docs/SPEC.md
```
Cara lain: ketik `explorer.exe .` di dalam folder `~/mini-os` untuk membukanya di File
Explorer, lalu seret file ke sana.

Pastikan:
```bash
ls ~/mini-os ~/mini-os/docs
```
muncul `AGENTS.md` di `~/mini-os` dan `SPEC.md` di `~/mini-os/docs`.

Buat `.gitignore` agar file sampah tidak ikut:
```bash
printf 'build/\n*.o\n*.iso\n*.bin\n.env\n!dist/os.iso\n' > ~/mini-os/.gitignore
git add -A && git commit -m "setup: aturan proyek" 
```

Kenapa `AGENTS.md` harus di folder tempat Hermes dijalankan: Hermes otomatis membaca
`AGENTS.md` dari folder kerja saat mulai, sehingga aturannya langsung aktif tanpa kamu tempel manual.

---

## Bagian D. Jalankan Hermes dan beri perintah

### Langkah 7: mulai
```bash
cd ~/mini-os
hermes
```
Selalu jalankan `hermes` dari folder `~/mini-os`.

Tips dasar:
- `/new` memulai percakapan baru (bersih). Berguna antar fase agar agent tidak kebanjiran konteks.
- `hermes -c` melanjutkan sesi terakhir kalau kamu keluar.
- Kerjakan **satu fase per perintah**. Jangan suruh "buat semuanya sekaligus".

### Perintah 0: perkenalan (tempel ini pertama kali)
```
Kamu akan mengerjakan Tugas Besar Mini-OS. Baca AGENTS.md dan docs/SPEC.md sampai selesai.
Setelah itu lakukan tiga hal saja:
1. Ringkas pemahamanmu dalam maksimal 10 poin: 8 komponen wajib dan hal-hal yang dilarang.
2. Tanyakan nama unik OS kepadaku (aku akan menjawabnya).
3. Cek apakah alat ini terpasang: qemu-system-i386, grub-mkrescue, xorriso, mformat, gcc -m32, make, git, python3.
Laporkan mana yang belum ada. Jangan menulis kode dan jangan memasang paket apa pun dulu.
```
Jawab nama OS yang kamu mau (misalnya yang unik dan mudah diingat). Nama ini muncul di banner dan prompt shell.

### Perintah Fase 0: kerangka dan "hello kernel"
```
Nama OS-nya: <ISI NAMA OS>.
Kerjakan Fase 0 saja sesuai AGENTS.md: buat kerangka repo, Makefile, linker.ld, grub.cfg,
dan kernel minimal yang mencetak teks ke VGA dan serial lalu bisa dijalankan dengan make run-serial.
Jika perlu memasang paket, sebutkan dulu paketnya dan tunggu aku setuju.
Setelah selesai: commit, laporkan hasil uji, lalu berhenti.
```

### Perintah per fase (template)
Salin template ini, ganti `N` dan nama fase sesuai tabel di bawah:
```
Lanjut ke Fase N: <NAMA FASE>.
Baca bagian terkait di docs/SPEC.md dan kerjakan fase ini saja, jangan fase berikutnya.
Jangan menambah fitur di luar SPEC. Uji di QEMU, tampilkan cuplikan log hasil uji nyata,
commit, perbarui docs/AI_USAGE.md dan docs/CATATAN_TEKNIS.md, lalu berhenti dan laporkan:
apa yang jadi, hasil uji, dan apa yang belum.
```

| N | Nama fase | Bagian SPEC |
|---|---|---|
| 1 | Boot + CLI (+ `make dist` dan `run-windows.bat`) | 5.1 dan 1b |
| 2 | Alokator memori | 5.6 |
| 3 | Thread + scheduler | 5.2 dan 5.3 |
| 4 | Mutex + race condition | 5.4 |
| 5 | Deadlock | 5.5 |
| 6 | Virtual File System | 5.7 |
| 7 | Proteksi dan hak akses | 5.8 |
| 8 | Otomatisasi uji + log bukti | 3 |
| 9 | README, AI_USAGE, audit akhir | 4 dan 6 |

Setelah tiap fase: **jalankan sendiri hasilnya** (Bagian E) sebelum lanjut. Kalau sudah puas,
ketik `/new`, lalu kirim template fase berikutnya, dan awali dengan:
```
Mulai sesi baru. Baca git log dan bagian akhir docs/CATATAN_TEKNIS.md untuk tahu progres terakhir.
```

### Perintah audit akhir (setelah Fase 9)
```
Lakukan audit akhir memakai checklist di docs/SPEC.md bagian 6. Jalankan semua uji di QEMU lagi,
laporkan dalam tabel: komponen, status LULUS/GAGAL, nama file log bukti. Jujur soal yang belum lulus.
Jangan menambah fitur. Perbaiki hanya yang gagal.
```

### Perintah darurat
Agent mulai menambah fitur di luar tugas:
```
Berhenti. Fitur itu ada di daftar Out of scope di AGENTS.md bagian 3. Batalkan perubahan itu
(git checkout atau hapus), catat idenya di docs/CATATAN_TEKNIS.md saja, lalu kembali ke fase yang sedang dikerjakan.
```

Agent macet pada satu bug:
```
Sudah beberapa kali gagal. Sederhanakan desainnya sesuai AGENTS.md. Jelaskan dulu penyebab
bug menurutmu dengan bukti dari log/QEMU, baru usulkan satu perbaikan kecil. Jangan menulis ulang file besar.
```

Agent mengaku "berhasil" tanpa bukti:
```
Tunjukkan bukti nyata: jalankan uji di QEMU dan tampilkan log serial-nya. Jangan mengarang output.
```

Kamu belum paham sebuah bagian (penting untuk demo!):
```
Jelaskan bagian <context switch / mutex / allocator / ...> yang kamu tulis, langkah demi langkah,
dengan bahasa mudah dan analogi, lalu tunjuk baris kodenya. Aku harus bisa menjelaskannya ke dosen.
```

---

## Bagian E. Cek hasilnya sendiri

Di folder `~/mini-os`:
```bash
make iso          # membuat file ISO yang bisa di-boot
make run-serial   # menjalankan di terminal (tanpa jendela)
make run          # menjalankan dengan jendela QEMU
make test         # menjalankan uji otomatis (setelah Fase 8)
```
- Di mode `run-serial`, **keluar dari QEMU** dengan menekan `Ctrl+A` lalu `X`.
- `make run` butuh tampilan grafis. Di Windows 11 (WSLg) jendela biasanya muncul sendiri.
  Kalau tidak muncul, pakai `make run-serial`, atau jalankan lewat QEMU Windows (Bagian F).
- Ketik `help` di prompt OS-mu untuk melihat daftar perintah.

Untuk screenshot laporan, pakai mode `make run` (jendela QEMU) bila tersedia, atau screenshot
terminal untuk mode serial. Screenshot dan laporan **kamu** yang kerjakan.

---

## Bagian F. Menjalankan di Windows (tanpa WSL)

Cara ini untuk mengecek hasil, mengambil screenshot, dan demo di laptop Windows biasa.

### Langkah 1: pasang QEMU for Windows (sekali saja)
1. Buka halaman unduhan QEMU di qemu.org (bagian **Windows**). Build Windows-nya dibuat oleh
   relawan dan tersedia di https://qemu.weilnetz.de/w64/ . Unduh versi **installer** (`.exe`).
2. Jalankan installer. Windows mungkin menampilkan peringatan keamanan; lanjutkan bila
   file memang kamu unduh dari sumber di atas.
3. Pakai lokasi bawaan: `C:\Program Files\qemu`.
4. Tambahkan ke **PATH** Windows kalau installer tidak menawarkannya: cari "Edit the system
   environment variables", Environment Variables, pilih `Path`, Edit, New, isi `C:\Program Files\qemu`.
5. Buka **PowerShell baru**, cek:
   ```powershell
   qemu-system-i386 --version
   ```

### Langkah 2: siapkan file demo (setelah Fase 1 selesai)
Di terminal Ubuntu (WSL), dari folder `~/mini-os`:
```bash
make dist
mkdir -p /mnt/c/Users/NAMAKAMU/Desktop/minios-demo
cp -r dist run-windows.bat /mnt/c/Users/NAMAKAMU/Desktop/minios-demo/
```
Ganti `NAMAKAMU` dengan nama user Windows kamu.

### Langkah 3: jalankan
Buka folder `minios-demo` di Desktop, lalu **klik dua kali `run-windows.bat`**.
Jendela QEMU terbuka dan OS-mu booting. Ketik perintah langsung di jendela itu.

Setiap kali agent mengubah kode, ulangi `make dist` dan salin lagi `dist` ke folder demo.
Folder `minios-demo` ini juga yang kamu bawa ke laptop lain untuk demo: cukup pasang QEMU di sana.

Catatan:
- Tidak perlu mengaktifkan fitur virtualisasi apa pun. OS-mu kecil dan berjalan baik dengan emulasi biasa.
- Pengujian otomatis (`make test`) tetap dijalankan di WSL.
- Kalau `run-windows.bat` tidak menemukan QEMU, periksa PATH di Langkah 1.

---

## Pemecahan masalah cepat

| Masalah | Solusi |
|---|---|
| `hermes: command not found` | `source ~/.bashrc`, lalu coba lagi |
| Hermes tidak mengikuti aturan | Pastikan menjalankan `hermes` dari `~/mini-os` dan `AGENTS.md` ada di sana |
| `grub-mkrescue` error / ISO gagal | `sudo apt install -y xorriso mtools grub-pc-bin grub-common` |
| Error saat compile `-m32` | `sudo apt install -y gcc-multilib` |
| Jendela QEMU tidak muncul di WSL | Pakai `make run-serial`, atau jalankan lewat QEMU Windows (Bagian F) |
| `qemu-system-i386` tidak dikenali di PowerShell | QEMU Windows belum ada di PATH. Tambahkan `C:\Program Files\qemu` ke PATH lalu buka PowerShell baru |
| Layar QEMU Windows hitam / tidak boot | Pastikan ISO terbaru (`make dist` lagi) dan jangan pakai opsi `-accel` |
| Agent lupa progres setelah `/new` | Kirim kalimat "Mulai sesi baru..." (lihat Bagian D) |
| Agent menggantung / kernel tidak merespons | `Ctrl+A` lalu `X` untuk keluar QEMU, minta agent cek log serial |

## Yang harus kamu kerjakan sendiri

- Memilih nama unik OS
- Menjalankan dan memahami hasil tiap fase
- Mengambil screenshot dan menulis laporan (Bab I-IV + Lampiran) memakai bahan dari
  `docs/CATATAN_TEKNIS.md`, `docs/AI_USAGE.md`, dan `docs/evidence/`
- Mengisi link repositori dan pembagian tugas anggota
