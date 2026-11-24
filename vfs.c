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

static bool copy_bounded(char* dest, size_t capacity, const char* src) {
    size_t i = 0;
    while (src[i] && i + 1 < capacity) { dest[i] = src[i]; i++; }
    dest[i] = '\0';
    return src[i] == '\0';
}

void vfs_init(void) {
    for (int i = 0; i < MAX_FILES; i++) {
        ramdisk[i].is_used = false;
        ramdisk[i].filename[0] = '\0';
        ramdisk[i].content[0] = '\0';
    }
    // Buat file default
    vfs_create("info_toko.txt", "SOS Minimarket - Jl. Soekarno Hatta Km.15 Balikpapan");
    vfs_create("struk.txt", "Belum ada transaksi tercatat.");
}

static int find_file(const char* filename) {
    if (!filename || !filename[0]) return -1;
    for (int i = 0; i < MAX_FILES; i++) {
        if (ramdisk[i].is_used && strcmp(ramdisk[i].filename, filename) == 0) {
            return i;
        }
    }
    return -1;
}

bool vfs_create(const char* filename, const char* content) {
    if (!filename || !content || !filename[0] || strlen(filename) >= MAX_FILENAME || strlen(content) >= MAX_FILE_SIZE) return false;
    if (find_file(filename) != -1) return false; // Sudah ada
    for (int i = 0; i < MAX_FILES; i++) {
        if (!ramdisk[i].is_used) {
            ramdisk[i].is_used = true;
            copy_bounded(ramdisk[i].filename, MAX_FILENAME, filename);
            copy_bounded(ramdisk[i].content, MAX_FILE_SIZE, content);
            thread_trace_crud_op("VFS", "CREATE", filename, 3);
            return true;
        }
    }
    return false;
}

const char* vfs_read(const char* filename) {
    int idx = find_file(filename);
    if (idx == -1) return NULL;
    thread_trace_crud_op("VFS", "READ", filename, 2);
    return ramdisk[idx].content;
}

bool vfs_update(const char* filename, const char* new_content) {
    if (!filename || !new_content || strlen(new_content) >= MAX_FILE_SIZE) return false;
    int idx = find_file(filename);
    if (idx == -1) return false;
    bool ok = copy_bounded(ramdisk[idx].content, MAX_FILE_SIZE, new_content);
    if (ok) thread_trace_crud_op("VFS", "UPDATE", filename, 3);
    return ok;
}

bool vfs_delete(const char* filename) {
    int idx = find_file(filename);
    if (idx == -1) return false;
    char deleted_name[MAX_FILENAME];
    copy_bounded(deleted_name, MAX_FILENAME, ramdisk[idx].filename);
    ramdisk[idx].is_used = false;
    ramdisk[idx].filename[0] = '\0';
    ramdisk[idx].content[0] = '\0';
    thread_trace_crud_op("VFS", "DELETE", deleted_name, 3);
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

void vfs_usage(size_t* file_count, size_t* stored_bytes) {
    size_t files = 0;
    size_t bytes = 0;
    for (int i = 0; i < MAX_FILES; i++) {
        if (ramdisk[i].is_used) {
            files++;
            bytes += strlen(ramdisk[i].filename) + strlen(ramdisk[i].content);
        }
    }
    if (file_count) *file_count = files;
    if (stored_bytes) *stored_bytes = bytes;
}