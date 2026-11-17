#include "mart.h"

static void print_banner(void) {
    term_set_color(14, 0); // Kuning cerah
    kprint("  __  __            _    ___  ____  \n");
    kprint(" |  \/  | __ _ _ __| |_ / _ \/ ___| \n");
    kprint(" | |\/| |/ _` | '__| __| | | \___ \ \n");
    kprint(" | |  | | (_| | |  | |_| |_| |___) |\n");
    kprint(" |_|  |_|\__,_|_|   \__|\___/|____/ v1.0\n");
    term_set_color(11, 0);
    kprint(" Sistem Operasi Kasir & Inventaris Minimarket\n");
    term_set_color(15, 0);
    kprint(" Ketik 'help' untuk melihat daftar perintah.\n\n");
}

static void print_help(void) {
    kprint("=== DAFTAR PERINTAH MARTOS ===\n");
    kprint("1. katalog                   : Tampilkan semua barang\n");
    kprint("2. cari <kata_kunci>         : Cari barang (misal: cari indomie)\n");
    kprint("3. beli <id> <jumlah>        : Transaksi kasir & simpan ke VFS\n");
    kprint("4. login <kasir|manager>     : Ganti hak akses pengguna (Syarat 8)\n");
    kprint("5. tambah <nama> <hrg> <stk> : Tambah barang - Manager only (Syarat 6 & 8)\n");
    kprint("6. hapus <id>                : Hapus barang - Manager only (Syarat 6 & 8)\n");
    kprint("7. meminfo | test_oom        : Cek RAM & uji Out of Memory (Syarat 6)\n");
    kprint("8. vfs_ls | vfs_read <file>  : Lihat & baca file di RAMDisk (Syarat 7)\n");
    kprint("   vfs_create <file> <isi>   : Buat file baru di RAMDisk\n");
    kprint("   vfs_update <file> <isi>   : Ubah isi file di RAMDisk\n");
    kprint("   vfs_del <file>            : Hapus file di RAMDisk\n");
    kprint("9. threads                   : Lihat status kernel thread (Syarat 2 & 3)\n");
    kprint("10. test_race <on|off>       : Uji Race Condition & Mutex (Syarat 4)\n");
    kprint("11. test_deadlock | fix_dl   : Uji Deadlock & Solusinya (Syarat 5)\n");
    kprint("12. clear                    : Bersihkan layar\n");
}

// Helper sederhana memecah argumen spasi
static int parse_args(char* line, char* argv[], int max_args) {
    int argc = 0;
    char* p = line;
    while (*p && argc < max_args) {
        while (*p == ' ') *p++ = '\0';
        if (*p == '\0') break;
        argv[argc++] = p;
        while (*p && *p != ' ') p++;
    }
    return argc;
}

static void execute_command(char* line) {
    char* argv[8];
    int argc = parse_args(line, argv, 8);
    if (argc == 0) return;

    if (strcmp(argv[0], "help") == 0) {
        print_help();
    } else if (strcmp(argv[0], "clear") == 0) {
        term_clear();
    } else if (strcmp(argv[0], "katalog") == 0) {
        cmd_list_barang();
    } else if (strcmp(argv[0], "cari") == 0) {
        if (argc < 2) kprint("Penggunaan: cari <kata_kunci>\n");
        else cmd_cari_barang(argv[1]);
    } else if (strcmp(argv[0], "beli") == 0) {
        if (argc < 3) kprint("Penggunaan: beli <id> <jumlah>\n");
        else cmd_beli_barang(atoi(argv[1]), atoi(argv[2]));
    } else if (strcmp(argv[0], "login") == 0) {
        if (argc < 2) kprint("Penggunaan: login <kasir|manager>\n");
        else cmd_login(argv[1]);
    } else if (strcmp(argv[0], "tambah") == 0) {
        if (argc < 4) kprint("Penggunaan: tambah <nama_tanpa_spasi> <harga> <stok>\n");
        else {
            cmd_tambah_barang(argv[1], atoi(argv[2]), atoi(argv[3]));
            kprint("[INFO] Perintah tambah selesai diproses.\n");
        }
    } else if (strcmp(argv[0], "hapus") == 0) {
        if (argc < 2) kprint("Penggunaan: hapus <id>\n");
        else cmd_hapus_barang(atoi(argv[1]));
    } else if (strcmp(argv[0], "meminfo") == 0) {
        cmd_meminfo();
    } else if (strcmp(argv[0], "test_oom") == 0) {
        cmd_test_oom();
    } else if (strcmp(argv[0], "vfs_ls") == 0) {
        vfs_list();
    } else if (strcmp(argv[0], "vfs_create") == 0) {
        if (argc < 3) kprint("Penggunaan: vfs_create <nama_file> <isi_teks>\n");
        else if (vfs_create(argv[1], argv[2])) kprint("[VFS] File berhasil dibuat.\n");
        else kprint("[VFS] Gagal membuat file (sudah ada / penuh).\n");
    } else if (strcmp(argv[0], "vfs_read") == 0) {
        if (argc < 2) kprint("Penggunaan: vfs_read <nama_file>\n");
        else {
            const char* data = vfs_read(argv[1]);
            if (data) { kprint("Isi file: "); kprint(data); kprint("\n"); }
            else kprint("[VFS] File tidak ditemukan.\n");
        }
    } else if (strcmp(argv[0], "vfs_update") == 0) {
        if (argc < 3) kprint("Penggunaan: vfs_update <nama_file> <isi_baru>\n");
        else if (vfs_update(argv[1], argv[2])) kprint("[VFS] File berhasil diperbarui.\n");
        else kprint("[VFS] File tidak ditemukan.\n");
    } else if (strcmp(argv[0], "vfs_del") == 0) {
        if (argc < 2) kprint("Penggunaan: vfs_del <nama_file>\n");
        else if (vfs_delete(argv[1])) kprint("[VFS] File berhasil dihapus.\n");
        else kprint("[VFS] File tidak ditemukan.\n");
    } else if (strcmp(argv[0], "threads") == 0) {
        cmd_threads();
    } else if (strcmp(argv[0], "test_race") == 0) {
        if (argc < 2) kprint("Penggunaan: test_race <on|off>\n");
        else if (strcmp(argv[1], "on") == 0) cmd_test_race(true);
        else cmd_test_race(false);
    } else if (strcmp(argv[0], "test_deadlock") == 0) {
        cmd_test_deadlock();
    } else if (strcmp(argv[0], "fix_dl") == 0) {
        cmd_fix_deadlock();
    } else {
        kprint("Perintah tidak dikenali: "); kprint(argv[0]); kprint("\n");
    }
}

void kernel_main(void) {
    term_init();
    mm_init();
    vfs_init();
    idt_init();
    scheduler_init();
    pit_init(100); // 100 Hz timer interrupt (10ms time slice)
    asm volatile("sti"); // Aktifkan hardware interrupts

    mart_init();
    print_banner();

    char cmd_buf[128];
    while (1) {
        term_set_color(10, 0);
        kprint("MartOS> ");
        term_set_color(15, 0);

        int idx = 0;
        while (1) {
            char c = keyboard_getchar();
            if (c == '\n') {
                kprint("\n");
                cmd_buf[idx] = '\0';
                break;
            } else if (c == '\b') {
                if (idx > 0) {
                    idx--;
                    kprint("\b");
                }
            } else if (idx < 126) {
                cmd_buf[idx++] = c;
                char tmp[2] = {c, '\0'};
                kprint(tmp);
            }
        }
        execute_command(cmd_buf);
    }
}
