#include "mart.h"

// Syarat 6: Alokator Memori Dinamis (First-Fit Free List Allocator)
#define HEAP_SIZE (64 * 1024) // 64 KB Heap Kernel
static uint8_t kernel_heap[HEAP_SIZE];

typedef struct BlockHeader {
    size_t size;
    bool is_free;
    struct BlockHeader* next;
} BlockHeader;

static BlockHeader* free_list = NULL;

void mm_init(void) {
    free_list = (BlockHeader*)kernel_heap;
    free_list->size = HEAP_SIZE - sizeof(BlockHeader);
    free_list->is_free = true;
    free_list->next = NULL;
}

void* kmalloc(size_t size) {
    if (size == 0) return NULL;
    // Align 4-byte
    size = (size + 3) & ~3;

    BlockHeader* curr = free_list;
    while (curr != NULL) {
        if (curr->is_free && curr->size >= size) {
            // Split block jika sisa ruang cukup untuk header baru
            if (curr->size > size + sizeof(BlockHeader) + 8) {
                BlockHeader* next_block = (BlockHeader*)((uint8_t*)curr + sizeof(BlockHeader) + size);
                next_block->size = curr->size - size - sizeof(BlockHeader);
                next_block->is_free = true;
                next_block->next = curr->next;

                curr->size = size;
                curr->next = next_block;
            }
            curr->is_free = false;
            return (void*)((uint8_t*)curr + sizeof(BlockHeader));
        }
        curr = curr->next;
    }
    return NULL; // Out of Memory (OOM)
}

void kfree(void* ptr) {
    if (!ptr) return;
    BlockHeader* header = (BlockHeader*)((uint8_t*)ptr - sizeof(BlockHeader));
    header->is_free = true;

    // Coalescing: gabungkan blok kosong yang bersebelahan
    BlockHeader* curr = free_list;
    while (curr != NULL && curr->next != NULL) {
        if (curr->is_free && curr->next->is_free) {
            curr->size += sizeof(BlockHeader) + curr->next->size;
            curr->next = curr->next->next;
        } else {
            curr = curr->next;
        }
    }
}

size_t mm_used_bytes(void) {
    size_t used = 0;
    BlockHeader* curr = free_list;
    while (curr != NULL) {
        if (!curr->is_free) used += curr->size;
        curr = curr->next;
    }
    return used;
}

// Satu baris tabel memori: label + angka (opsional diberi satuan " bytes").
static void mem_row(const char* label, int value, bool with_unit, const int* w) {
    char buf[24];
    int n = 0;
    char tmp[12]; int t = 0;
    unsigned int v = value < 0 ? 0u : (unsigned int)value;
    if (v == 0) tmp[t++] = '0';
    while (v > 0) { tmp[t++] = (char)('0' + v % 10); v /= 10; }
    while (t > 0) buf[n++] = tmp[--t];
    if (with_unit) { const char* u = " bytes"; while (*u) buf[n++] = *u++; }
    buf[n] = '\0';
    tbl_cell(label, w[0], false);
    tbl_cell(buf, w[1], true);
    tbl_end();
}

void cmd_meminfo(void) {
    size_t used = mm_used_bytes();
    size_t free_mem = 0;
    int blocks = 0;

    BlockHeader* curr = free_list;
    while (curr != NULL) {
        blocks++;
        if (curr->is_free) free_mem += curr->size;
        curr = curr->next;
    }

    static const int MW[2] = { 18, 14 };
    kprint("=== STATUS MEMORI KERNEL (HEAP 64 KB) ===\n");
<<<<<<< Updated upstream
    kprint("Total Kapasitas : "); kprint_int(HEAP_SIZE); kprint(" bytes\n");
    kprint("Memori Terpakai : "); kprint_int((int)used); kprint(" bytes\n");
    kprint("Memori Tersedia : "); kprint_int((int)free_mem); kprint(" bytes\n");
    kprint("Jumlah Blok     : "); kprint_int(blocks); kprint("\n");
=======
    tbl_border(MW, 2);
    tbl_cell("KETERANGAN", MW[0], false); tbl_cell("NILAI", MW[1], true); tbl_end();
    tbl_border(MW, 2);
    mem_row("Total Kapasitas", HEAP_SIZE, true, MW);
    mem_row("Payload Terpakai", (int)used, true, MW);
    mem_row("Memori Tersedia", (int)free_mem, true, MW);
    mem_row("Jumlah Blok", blocks, false, MW);
    tbl_border(MW, 2);
>>>>>>> Stashed changes
}

void cmd_test_oom(void) {
    kprint("[TEST OOM] Mengalokasikan blok 4KB berulang kali sampai heap penuh...\n");
    void* temp_ptrs[32];
    int count = 0;

    for (int i = 0; i < 32; i++) {
        void* p = kmalloc(4096);
        if (p == NULL) {
            term_set_color(12, 0); // Merah
            kprint("[AMAN] Out of Memory (OOM) terdeteksi pada alokasi ke-");
            kprint_int(i + 1);
            kprint("! Kernel tidak crash.\n");
            term_set_color(15, 0);
            break;
        }
        temp_ptrs[count++] = p;
        kprint("  -> Alokasi 4096 bytes berhasil (#"); kprint_int(count); kprint(")\n");
    }

    cmd_meminfo();
    kprint("[CLEANUP] Melepaskan kembali seluruh memori pengujian (kfree)...\n");
    for (int i = 0; i < count; i++) {
        kfree(temp_ptrs[i]);
    }
    cmd_meminfo();
}