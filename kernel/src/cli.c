#include "../include/kernel.h"
#include "../include/cli.h"
#include "../include/memory.h"
#include "../include/vfs.h"
#include "../include/task.h"
#include "../include/sync.h"

void cli_print_logo(void) {
    vga_set_color(10, 0); // Warna Hijau Terang
    vga_print("=========================================\n");
    vga_print("  __  __ ___ _  _ ___ - ___  ____      \n");
    vga_print(" |  \\/  |_ _| \\| |_ _|  / _ \\/ ___|    \n");
    vga_print(" | |\\/| || || .` || |  | | | \\___ \\    \n");
    vga_print(" |_|  |_|___|_|\\_|___|  \\___/|____/    \n");
    vga_print("=========================================\n");
    vga_set_color(7, 0); // Kembalikan ke warna default
}

void cli_init(void) {
    vga_print("\nKetik 'help' untuk melihat daftar perintah.\n");
}

void cli_process_command(const char* cmd) {
    if (cmd[0] == '\0') return;

    if (cmd[0] == 'h' && cmd[1] == 'e' && cmd[2] == 'l' && cmd[3] == 'p') {
        vga_print("\nDaftar Perintah CLI:\n");
        vga_print("  help      - Menampilkan bantuan ini\n");
        vga_print("  version   - Menampilkan versi Mini-OS\n");
        vga_print("  meminfo   - Status alokasi memori dinamis\n");
        vga_print("  ls        - List file di VFS RAMDisk\n");
        vga_print("  tasks     - Status thread & scheduler\n");
        vga_print("  clear     - Membersihkan layar\n");
    } else if (cmd[0] == 'v' && cmd[1] == 'e' && cmd[2] == 'r' && cmd[3] == 's' && cmd[4] == 'i' && cmd[5] == 'o' && cmd[6] == 'n') {
        vga_print("\nMini-OS v1.0.0 (x86 Bare-Metal Kernel)\n");
    } else if (cmd[0] == 'm' && cmd[1] == 'e' && cmd[2] == 'm' && cmd[3] == 'i' && cmd[4] == 'n' && cmd[5] == 'f' && cmd[6] == 'o') {
        print_memory_stats();
    } else if (cmd[0] == 'l' && cmd[1] == 's') {
        vfs_list();
    } else if (cmd[0] == 't' && cmd[1] == 'a' && cmd[2] == 's' && cmd[3] == 'k' && cmd[4] == 's') {
        print_thread_states();
    } else if (cmd[0] == 'c' && cmd[1] == 'l' && cmd[2] == 'e' && cmd[3] == 'a' && cmd[4] == 'r') {
        vga_clear();
        cli_print_logo();
    } else {
        vga_print("\nPerintah tidak dikenal. Ketik 'help'.\n");
    }
}

void cli_run(void) {
    cli_init();
    char buffer[64];
    int idx = 0;

    while (1) {
        vga_print("\nMiniOS> ");
        idx = 0;
        
        while (1) {
            char c = serial_getchar(); // Menerima input via terminal QEMU
            if (c == '\r' || c == '\n') {
                buffer[idx] = '\0';
                vga_putchar('\n');
                break;
            } else if (c == '\b' && idx > 0) {
                idx--;
                vga_putchar('\b');
            } else if (idx < 63) {
                buffer[idx++] = c;
                vga_putchar(c);
            }
        }
        
        cli_process_command(buffer);
    }
}