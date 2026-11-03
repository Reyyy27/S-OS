#include "../include/kernel.h"
#include "../include/cli.h"
#include "../include/task.h"
#include "../include/memory.h"
#include "../include/vfs.h"
#include "../include/sync.h"
#include "../include/protect.h"

void kmain(void) {
    // Inisialisasi Driver Display & Serial
    vga_clear();
    serial_init();

    // Inisialisasi Subsystem Kernel
    memory_init();
    vfs_init();
    task_sys_init();
    protect_init();

    // Cetak Banner & Logo ASCII Booting
    cli_print_logo();
    vga_print("Mini-OS Kernel Berhasil Di-boot!\n");
    serial_print("[KERNEL] Mini-OS booted successfully.\n");

    // Jalankan Shell CLI Internal
    cli_run();
}