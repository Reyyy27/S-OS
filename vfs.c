#include "mart.h"

// Syarat 7: Virtual File System Sederhana berbasis RAMDisk
#define MAX_FILES 16
#define MAX_FILENAME 32
#define MAX_FILE_SIZE 512

typedef struct {
    char filename[MAX_FILENAME];
    char content[MAX_FILE_SIZE];
    bool is_used;
} RamFile;

static RamFile ramdisk[MAX_FILES];

void vfs_init(void) {
    for (int i = 0; i < MAX_FILES; i++) {
        ramdisk[i].is_used = false;
        ramdisk[i].filename[0] = '\0';
        ramdisk[i].content[0] = '\0';
    }
    // Buat file default
    vfs_create("info_toko.txt", "MartOS Minimarket - Jl. Soekarno Hatta Km.15 Balikpapan");
    vfs_create("struk.txt", "Belum ada transaksi tercatat.");
}

static int find_file(const char* filename) {
    for (int i = 0; i < MAX_FILES; i++) {
        if (ramdisk[i].is_used && strcmp(ramdisk[i].filename, filename) == 0) {
            return i;
        }
    }
    return -1;
}

bool vfs_create(const char* filename, const char* content) {
    if (find_file(filename) != -1) return false; // Sudah ada
    for (int i = 0; i < MAX_FILES; i++) {
        if (!ramdisk[i].is_used) {
            ramdisk[i].is_used = true;
            strcpy(ramdisk[i].filename, filename);
            strcpy(ramdisk[i].content, content);
            return true;
        }
    }
    return false;
}

const char* vfs_read(const char* filename) {
    int idx = find_file(filename);
    if (idx == -1) return NULL;
    return ramdisk[idx].content;
}

bool vfs_update(const char* filename, const char* new_content) {
    int idx = find_file(filename);
    if (idx == -1) return false;
    strcpy(ramdisk[idx].content, new_content);
    return true;
}

bool vfs_delete(const char* filename) {
    int idx = find_file(filename);
    if (idx == -1) return false;
    ramdisk[idx].is_used = false;
    ramdisk[idx].filename[0] = '\0';
    ramdisk[idx].content[0] = '\0';
    return true;
}

void vfs_list(void) {
    kprint("=== DAFTAR FILE DI RAMDISK (VFS) ===\n");
    int count = 0;
    for (int i = 0; i < MAX_FILES; i++) {
        if (ramdisk[i].is_used) {
            kprint(" - ");
            kprint(ramdisk[i].filename);
            kprint(" (");
            kprint_int((int)strlen(ramdisk[i].content));
            kprint(" bytes)\n");
            count++;
        }
    }
    if (count == 0) kprint(" (RAMDisk kosong)\n");
}
