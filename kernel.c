#include "mart.h"

static void print_banner(void) {
    term_set_color(14, 0); // Kuning cerah
    kprint("  ____   ___  ____  \n");
    kprint(" / ___| / _ \\ / ___| \n");
    kprint(" \\___ \\| | | \\___ \\ \n");
    kprint("  ___) | |_| |___) |\n");
    kprint(" |____/ \\___/|____/ v1.0\n");
    term_set_color(11, 0);
    kprint(" Sistem Operasi Kasir & Inventaris Minimarket\n");
    term_set_color(15, 0);
    kprint("\n Press any key to enter OS...\n");
}

static void print_help(void) {
    kprint("=== MENU SOS (ketik nomor untuk memilih) ===\n");
    kprint("1. katalog                   : Tampilkan semua barang\n");
    kprint("2. cari <kata_kunci>         : Cari barang (misal: cari indomie)\n");
    kprint("3. beli <id> <jumlah>        : Transaksi kasir & simpan ke VFS\n");
    kprint("4. login <kasir|manager>     : Ganti hak akses pengguna (Syarat 8)\n");
    kprint("5. tambah <nama> <hrg> <stk> : Tambah barang - Manager only (Syarat 6 & 8)\n");
    kprint("6. hapus <id>                : Hapus barang - Manager only (Syarat 6 & 8)\n");
    kprint("7. meminfo                   : Lihat penggunaan heap\n");
    kprint("8. vfs_ls                    : Lihat file di RAMDisk\n");
    kprint("9. threads                   : Lihat status kernel thread (Syarat 2 & 3)\n");
    kprint("10. test_race <on|off>       : Uji Race Condition & Mutex (Syarat 4)\n");
    kprint("11. test_deadlock            : Uji deadlock (fix_dl untuk solusinya)\n");
    kprint("12. clear                    : Bersihkan layar\n");
    kprint("13. ubah <id> <nama> <hrg> <stk> : Ubah data barang (Manager only)\n");
    kprint("14. demo_rr <n> <tick...>   : Jalankan n task kernel via PIT (1-200 tick/task)\n");
    kprint("15. exit                     : Matikan SOS dan keluar dari QEMU\n");
    kprint("   Pilih angka saja; sistem akan meminta parameter jika diperlukan.\n");
    kprint("   Perintah tambahan: test_oom, fix_dl, vfs_read/create/update/del.\n");
}

static void wait_for_start_key(void) {
    while (1) {
        char key = keyboard_getchar();
        if ((uint8_t)key != 0x80 && (uint8_t)key != 0x81) return;
    }
}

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

static void join_args(char* dest, size_t capacity, char* argv[], int first, int argc) {
    size_t used = 0;
    dest[0] = '\0';
    for (int a = first; a < argc; a++) {
        if (a > first && used + 1 < capacity) dest[used++] = ' ';
        for (size_t i = 0; argv[a][i] && used + 1 < capacity; i++) dest[used++] = argv[a][i];
    }
    dest[used] = '\0';
}

static void expand_menu_number(char* line) {
    static const char* const commands[] = {
        "katalog", "cari", "beli", "login", "tambah", "hapus",
        "meminfo", "vfs_ls", "threads", "test_race", "test_deadlock", "clear", "ubah", "demo_rr", "exit"
    };
    if (line[0] < '1' || line[0] > '9') return;
    int number = line[0] - '0';
    int offset = 1;
    if (line[offset] >= '0' && line[offset] <= '9') number = number * 10 + line[offset++] - '0';
    if (number < 1 || number > 15 || (line[offset] != '\0' && line[offset] != ' ')) return;
    while (line[offset] == ' ') offset++;

    char expanded[128];
    int out = 0;
    const char* command = commands[number - 1];
    while (*command) expanded[out++] = *command++;
    if (line[offset]) {
        expanded[out++] = ' ';
        while (line[offset] && out < 126) expanded[out++] = line[offset++];
    }
    expanded[out] = '\0';
    strcpy(line, expanded);
}

static bool parse_nonnegative_int(const char* text, int* value) {
    if (!text || !text[0]) return false;
    int result = 0;
    for (size_t i = 0; text[i]; i++) {
        if (text[i] < '0' || text[i] > '9') return false;
        int digit = text[i] - '0';
        if (result > (2147483647 - digit) / 10) return false;
        result = result * 10 + digit;
    }
    *value = result;
    return true;
}

static void print_live_status(void) {
    size_t files = 0, vfs_bytes = 0;
    vfs_usage(&files, &vfs_bytes);
    term_set_color(10, 0);
    kprint("SOS [heap "); kprint_int((int)mm_used_bytes()); kprint("/65536B | vfs ");
    kprint_int((int)files); kprint("/16, "); kprint_int((int)vfs_bytes); kprint("B]> ");
    term_set_color(15, 0);
}

static void read_input_line(const char* prompt, char* buffer, size_t capacity) {
    size_t idx = 0;
    if (prompt) kprint(prompt);
    while (1) {
        char c = keyboard_getchar();
        if ((uint8_t)c == 0x80) {
            term_scroll_view(1);
        } else if ((uint8_t)c == 0x81) {
            term_scroll_view(-1);
        } else if (c == '\n') {
            kprint("\n");
            buffer[idx] = '\0';
            return;
        } else if (c == '\b') {
            if (idx > 0) {
                idx--;
                kprint("\b");
            }
        } else if (idx + 1 < capacity) {
            c = ascii_to_lower(c);
            buffer[idx++] = c;
            char tmp[2] = { c, '\0' };
            kprint(tmp);
        }
    }
}

static void prepend_command(char* line, size_t capacity, const char* command) {
    char args[128];
    size_t i = 0;
    while (line[i] && i + 1 < sizeof(args)) { args[i] = line[i]; i++; }
    args[i] = '\0';
    i = 0;
    while (command[i] && i + 1 < capacity) { line[i] = command[i]; i++; }
    if (args[0] && i + 1 < capacity) line[i++] = ' ';
    size_t j = 0;
    while (args[j] && i + 1 < capacity) line[i++] = args[j++];
    line[i] = '\0';
}

static void prompt_menu_arguments(char* line, size_t capacity) {
    if (strcmp(line, "2") == 0) {
        read_input_line("Kata kunci: ", line, capacity);
        if (line[0]) prepend_command(line, capacity, "cari");
    } else if (strcmp(line, "3") == 0) {
        read_input_line("ID dan jumlah (contoh: 1 2): ", line, capacity);
        if (line[0]) prepend_command(line, capacity, "beli");
    } else if (strcmp(line, "4") == 0) {
        read_input_line("Role (kasir/manager): ", line, capacity);
        if (line[0]) prepend_command(line, capacity, "login");
    } else if (strcmp(line, "5") == 0) {
        read_input_line("Nama harga stok (contoh: susu_uht 6000 30): ", line, capacity);
        if (line[0]) prepend_command(line, capacity, "tambah");
    } else if (strcmp(line, "6") == 0) {
        read_input_line("ID barang: ", line, capacity);
        if (line[0]) prepend_command(line, capacity, "hapus");
    } else if (strcmp(line, "10") == 0) {
        read_input_line("Tes race (on/off): ", line, capacity);
        if (line[0]) prepend_command(line, capacity, "test_race");
    } else if (strcmp(line, "13") == 0) {
        read_input_line("ID nama harga stok: ", line, capacity);
        if (line[0]) prepend_command(line, capacity, "ubah");
    } else if (strcmp(line, "14") == 0) {
        read_input_line("Jumlah task dan kebutuhan CPU tick (contoh: 3 5 8 4): ", line, capacity);
        if (line[0]) prepend_command(line, capacity, "demo_rr");
    }
}

static void execute_command(char* line) {
    for (int i = 0; line[i]; i++) line[i] = ascii_to_lower(line[i]);
    expand_menu_number(line);
    char* argv[128];
    int argc = parse_args(line, argv, 128);
    if (argc == 0) return;

    if (strcmp(argv[0], "help") == 0) {
        print_help();
    } else if (strcmp(argv[0], "exit") == 0) {
        kprint("Mematikan SOS...\n");
        asm volatile("cli");
        asm volatile("outw %0, %1" : : "a"((uint16_t)0x2000), "Nd"((uint16_t)0x0604));
        asm volatile("outw %0, %1" : : "a"((uint16_t)0x2000), "Nd"((uint16_t)0xB004));
        asm volatile("outl %0, %1" : : "a"((uint32_t)0), "Nd"((uint16_t)0x00F4));
        for (;;) asm volatile("hlt");
    } else if (strcmp(argv[0], "clear") == 0) {
        term_clear();
    } else if (strcmp(argv[0], "katalog") == 0) {
        cmd_list_barang();
    } else if (strcmp(argv[0], "cari") == 0) {
        if (argc < 2) kprint("Penggunaan: cari <kata_kunci>\n");
        else {
            char keyword[128];
            join_args(keyword, sizeof(keyword), argv, 1, argc);
            for (size_t i = 0; keyword[i]; i++) if (keyword[i] == ' ') keyword[i] = '_';
            cmd_cari_barang(keyword);
        }
    } else if (strcmp(argv[0], "beli") == 0) {
        int id, qty;
        if (argc < 3 || !parse_nonnegative_int(argv[1], &id) || !parse_nonnegative_int(argv[2], &qty) || id == 0 || qty == 0)
            kprint("Penggunaan: beli <id_positif> <jumlah_positif>\n");
        else cmd_beli_barang(id, qty);
    } else if (strcmp(argv[0], "login") == 0) {
        if (argc < 2) kprint("Penggunaan: login <kasir|manager>\n");
        else cmd_login(argv[1]);
    } else if (strcmp(argv[0], "tambah") == 0) {
        int price, stock;
        if (argc < 4 || !parse_nonnegative_int(argv[2], &price) || !parse_nonnegative_int(argv[3], &stock))
            kprint("Penggunaan: tambah <nama_tanpa_spasi> <harga> <stok>\n");
        else if (cmd_tambah_barang(argv[1], price, stock)) kprint("[SUKSES] Barang berhasil ditambahkan.\n");
    } else if (strcmp(argv[0], "hapus") == 0) {
        int id;
        if (argc < 2 || !parse_nonnegative_int(argv[1], &id) || id == 0) kprint("Penggunaan: hapus <id_positif>\n");
        else cmd_hapus_barang(id);
    } else if (strcmp(argv[0], "ubah") == 0) {
        int id, price, stock;
        if (argc < 5 || !parse_nonnegative_int(argv[1], &id) || id == 0 ||
            !parse_nonnegative_int(argv[3], &price) || !parse_nonnegative_int(argv[4], &stock))
            kprint("Penggunaan: ubah <id> <nama_tanpa_spasi> <harga> <stok>\n");
        else cmd_ubah_barang(id, argv[2], price, stock);
    } else if (strcmp(argv[0], "meminfo") == 0) {
        cmd_meminfo();
    } else if (strcmp(argv[0], "test_oom") == 0) {
        cmd_test_oom();
    } else if (strcmp(argv[0], "vfs_ls") == 0) {
        vfs_list();
    } else if (strcmp(argv[0], "vfs_create") == 0) {
        if (argc < 3) kprint("Penggunaan: vfs_create <nama_file> <isi_teks>\n");
        else {
            char content[512]; join_args(content, sizeof(content), argv, 2, argc);
            if (vfs_create(argv[1], content)) kprint("[VFS] File berhasil dibuat.\n");
            else kprint("[VFS] Gagal membuat file (nama duplikat / ukuran melewati batas / penuh).\n");
        }
    } else if (strcmp(argv[0], "vfs_read") == 0) {
        if (argc < 2) kprint("Penggunaan: vfs_read <nama_file>\n");
        else {
            const char* data = vfs_read(argv[1]);
            if (data) { kprint("Isi file: "); kprint(data); kprint("\n"); }
            else kprint("[VFS] File tidak ditemukan.\n");
        }
    } else if (strcmp(argv[0], "vfs_update") == 0) {
        if (argc < 3) kprint("Penggunaan: vfs_update <nama_file> <isi_baru>\n");
        else {
            char content[512]; join_args(content, sizeof(content), argv, 2, argc);
            if (vfs_update(argv[1], content)) kprint("[VFS] File berhasil diperbarui.\n");
            else kprint("[VFS] File tidak ditemukan atau isi terlalu besar.\n");
        }
    } else if (strcmp(argv[0], "vfs_del") == 0) {
        if (argc < 2) kprint("Penggunaan: vfs_del <nama_file>\n");
        else {
            if (vfs_delete(argv[1])) kprint("[VFS] File berhasil dihapus.\n");
            else kprint("[VFS] File tidak ditemukan.\n");
        }
    } else if (strcmp(argv[0], "threads") == 0) {
        cmd_threads();
    } else if (strcmp(argv[0], "test_race") == 0) {
        if (argc < 2) kprint("Penggunaan: test_race <on|off>\n");
        else if (strcmp(argv[1], "on") == 0) cmd_test_race(true);
        else cmd_test_race(false);
    } else if (strcmp(argv[0], "demo_rr") == 0) {
        int task_count;
        if (argc < 3 || !parse_nonnegative_int(argv[1], &task_count) ||
            task_count < 1 || task_count >= THREAD_MAX_THREADS ||
            argc != task_count + 2) {
            kprint("Penggunaan: demo_rr <jumlah_task 1-7> <tick_task1> ... <tick_taskN>\n");
        } else {
            uint32_t cpu_budgets[THREAD_MAX_THREADS - 1];
            bool valid_budgets = true;
            for (int i = 0; i < task_count; i++) {
                int budget;
                if (!parse_nonnegative_int(argv[i + 2], &budget) ||
                    budget < 1 || budget > RR_MAX_BURST_TICKS) {
                    valid_budgets = false;
                    break;
                }
                cpu_budgets[i] = (uint32_t)budget;
            }
            if (!valid_budgets) {
                kprint("[DEMO] Setiap beban CPU harus berupa 1-");
                kprint_int(RR_MAX_BURST_TICKS);
                kprint(" tick.\n");
            } else {
                cmd_demo_round_robin(task_count, cpu_budgets);
            }
        }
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
    idt_init();
    scheduler_init();
    pit_init(100); // 100 Hz timer interrupt (10ms time slice)
    asm volatile("sti"); // Aktifkan hardware interrupts

    vfs_init();
    mart_init();
    print_banner();
    wait_for_start_key();
    kprint("\nOS siap. Berikut menu perintah:\n\n");
    print_help();

    char cmd_buf[128];
    while (1) {
        print_live_status();
        read_input_line(NULL, cmd_buf, sizeof(cmd_buf));
        prompt_menu_arguments(cmd_buf, sizeof(cmd_buf));
        execute_command(cmd_buf);
    }
}
