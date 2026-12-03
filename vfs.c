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
static Mutex mutex_vfs;

static bool copy_bounded(char* dest, size_t capacity, const char* src) {
    size_t i = 0;
    while (src[i] && i + 1 < capacity) { dest[i] = src[i]; i++; }
    dest[i] = '\0';
    return src[i] == '\0';
}

void vfs_init(void) {
    mutex_init(&mutex_vfs, "mutex_vfs");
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
    mutex_lock(&mutex_vfs);
    if (find_file(filename) != -1) {
        mutex_unlock(&mutex_vfs);
        return false;
    }
    for (int i = 0; i < MAX_FILES; i++) {
        if (!ramdisk[i].is_used) {
            ramdisk[i].is_used = true;
            copy_bounded(ramdisk[i].filename, MAX_FILENAME, filename);
            copy_bounded(ramdisk[i].content, MAX_FILE_SIZE, content);
            mutex_unlock(&mutex_vfs);
            return true;
        }
    }
    mutex_unlock(&mutex_vfs);
    return false;
}

const char* vfs_read(const char* filename) {
    mutex_lock(&mutex_vfs);
    int idx = find_file(filename);
    const char* content = idx == -1 ? NULL : ramdisk[idx].content;
    mutex_unlock(&mutex_vfs);
    return content;
}

bool vfs_update(const char* filename, const char* new_content) {
    if (!filename || !new_content || strlen(new_content) >= MAX_FILE_SIZE) return false;
    mutex_lock(&mutex_vfs);
    int idx = find_file(filename);
    if (idx == -1) {
        mutex_unlock(&mutex_vfs);
        return false;
    }
    bool ok = copy_bounded(ramdisk[idx].content, MAX_FILE_SIZE, new_content);
    mutex_unlock(&mutex_vfs);
    return ok;
}

bool vfs_delete(const char* filename) {
    mutex_lock(&mutex_vfs);
    int idx = find_file(filename);
    if (idx == -1) {
        mutex_unlock(&mutex_vfs);
        return false;
    }
    ramdisk[idx].is_used = false;
    ramdisk[idx].filename[0] = '\0';
    ramdisk[idx].content[0] = '\0';
    mutex_unlock(&mutex_vfs);
    return true;
}

void vfs_list(void) {
    static const int FW[3] = { 3, 24, 10 };
    mutex_lock(&mutex_vfs);
    kprint("=== DAFTAR FILE DI RAMDISK (VFS) ===\n");
    tbl_border(FW, 3);
    tbl_cell("NO", FW[0], true); tbl_cell("NAMA FILE", FW[1], false);
    tbl_cell("UKURAN", FW[2], true); tbl_end();
    tbl_border(FW, 3);
    int count = 0;
    for (int i = 0; i < MAX_FILES; i++) {
        if (ramdisk[i].is_used) {
            count++;
            tbl_cell_int(count, FW[0]);
            tbl_cell(ramdisk[i].filename, FW[1], false);
            // ukuran dalam byte, mis. "12 bytes"
            char size_text[20];
            int n = 0;
            int size = (int)strlen(ramdisk[i].content);
            char tmp[12]; int t = 0;
            if (size == 0) tmp[t++] = '0';
            while (size > 0) { tmp[t++] = (char)('0' + size % 10); size /= 10; }
            while (t > 0) size_text[n++] = tmp[--t];
            const char* unit = " bytes";
            for (const char* q = unit; *q; q++) size_text[n++] = *q;
            size_text[n] = '\0';
            tbl_cell(size_text, FW[2], true);
            tbl_end();
        }
    }
    if (count == 0) {
        tbl_cell("(RAMDisk kosong)", 3 + 24 + 10 + 6, false);
        tbl_end();
    }
    tbl_border(FW, 3);
    mutex_unlock(&mutex_vfs);
}

void vfs_usage(size_t* file_count, size_t* stored_bytes) {
    mutex_lock(&mutex_vfs);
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
    mutex_unlock(&mutex_vfs);
}