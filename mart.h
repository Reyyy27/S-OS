#ifndef MART_H
#define MART_H

#include <stdint.h>
#include <stddef.h>
#include <stdbool.h>

// ==========================================
// 1. PORT I/O & TERMINAL VGA (Syarat 1)
// ==========================================
static inline void outb(uint16_t port, uint8_t val) {
    asm volatile ( "outb %0, %1" : : "a"(val), "Nd"(port) );
}

static inline uint8_t inb(uint16_t port) {
    uint8_t ret;
    asm volatile ( "inb %1, %0" : "=a"(ret) : "Nd"(port) );
    return ret;
}

void term_init(void);
void term_clear(void);
void term_set_color(uint8_t fg, uint8_t bg);
void term_scroll_view(int lines);
void kprint(const char* str);
void kprint_int(int num);
void kprint_hex(uint32_t num);
char keyboard_getchar(void);

// Helper tabel ASCII: tbl_border -> (tbl_cell ... tbl_end) per baris -> tbl_border
void tbl_border(const int* widths, int cols);
void tbl_cell(const char* text, int width, bool right);
void tbl_cell_int(int value, int width);
void tbl_end(void);
char ascii_to_lower(char c);

// String utilities (freestanding)
size_t strlen(const char* str);
int strcmp(const char* s1, const char* s2);
int strncmp(const char* s1, const char* s2, size_t n);
char* strcpy(char* dest, const char* src);
bool str_contains_icase(const char* haystack, const char* needle);
int atoi(const char* str);

// ==========================================
// 2. ALOKATOR MEMORI DINAMIS (Syarat 6)
// ==========================================
void mm_init(void);
void* kmalloc(size_t size);
void kfree(void* ptr);
void cmd_meminfo(void);
size_t mm_used_bytes(void);
void cmd_test_oom(void);

// ==========================================
// 3. VIRTUAL FILE SYSTEM / RAMDISK (Syarat 7)
// ==========================================
void vfs_init(void);
bool vfs_create(const char* filename, const char* content);
const char* vfs_read(const char* filename);
bool vfs_update(const char* filename, const char* new_content);
bool vfs_delete(const char* filename);
void vfs_list(void);
void vfs_usage(size_t* file_count, size_t* stored_bytes);

// ==========================================
// 4. THREAD, SCHEDULER & SINKRONISASI (Syarat 2, 3, 4, 5)
// ==========================================
typedef enum {
    THREAD_NEW,
    THREAD_READY,
    THREAD_RUNNING,
    THREAD_WAITING,
    THREAD_TERMINATED
} ThreadState;

<<<<<<< Updated upstream
=======
#define THREAD_MAX_THREADS 12
#define THREAD_CONTEXT_SIZE 64

typedef int (*ThreadContextEntry)(void* context);

>>>>>>> Stashed changes
typedef struct {
    int tid;
    char name[24];
    ThreadState state;
    uint32_t esp;
    uint8_t stack[4096];
    bool active;
    const char* wait_reason;
<<<<<<< Updated upstream
=======
    volatile uint32_t cpu_ticks;
    volatile uint32_t turns;     // berapa kali dapat giliran CPU
    volatile uint32_t preempts;  // berapa kali di-preempt oleh PIT (kuantum habis)
    ThreadContextEntry context_entry;
    uint32_t context_size;
    uint32_t context_words[THREAD_CONTEXT_SIZE / sizeof(uint32_t)];
    int result_code;
    bool has_result;
>>>>>>> Stashed changes
} TCB;

typedef struct {
    volatile int locked;
    int owner_tid;
    const char* name;
} Mutex;

void idt_init(void);
void pit_init(uint32_t freq);
void scheduler_init(void);
int thread_create(const char* name, void (*entry)(void));
<<<<<<< Updated upstream
=======
int thread_create_with_context(const char* name, const char* job_type,
                               ThreadContextEntry entry, const void* context, size_t context_size);
bool thread_join(int tid, void* context_out, size_t context_size);
int thread_available_slots(void);
>>>>>>> Stashed changes
void thread_yield(void);
void thread_sleep_ticks(int ticks);
void cmd_threads(void);

void mutex_init(Mutex* m, const char* name);
void mutex_lock(Mutex* m);
void mutex_unlock(Mutex* m);

<<<<<<< Updated upstream
void cmd_test_race(bool use_mutex);
void cmd_demo_round_robin(void);
=======
void cmd_rr(const char* a, const char* b, const char* c); // rr | rr <A> <B> <C> | rr help
void cmd_demo_thread(void);         // demo siklus hidup thread NEW..TERMINATED
void cmd_race(const char* mode);    // race | race off | race on
>>>>>>> Stashed changes
void cmd_test_deadlock(void);
void cmd_fix_deadlock(void);

// ==========================================
// 5. APLIKASI KASIR & PROTEKSI HAK AKSES (Syarat 1 & 8)
// ==========================================
typedef enum {
    ROLE_KASIR = 0,
    ROLE_MANAGER = 1
} UserRole;

typedef struct Barang {
    int id;
    char nama[32];
    int harga;
    int stok;
    struct Barang* next;
} Barang;

void mart_init(void);
void cmd_login(const char* role_str);
void cmd_list_barang(void);
void cmd_cari_barang(const char* keyword);
bool cmd_tambah_barang(const char* nama, int harga, int stok);
bool cmd_ubah_barang(int id, const char* nama, int harga, int stok);
bool cmd_hapus_barang(int id);
void cmd_beli_barang(int id, int qty);

// ==========================================
// 6. EKSTENSI THREAD & ROUND-ROBIN DINAMIS (QUANTUM TETAP STATIS)
// ==========================================
typedef struct DynThreadRecord {
    int tid;
    char name[32];
    char op_detail[48];
    ThreadState state;
    uint32_t quantum_used;
    uint32_t total_ticks;
    uint32_t burst_ticks;
    bool active;
    struct DynThreadRecord* next;
} DynThreadRecord;

typedef struct DynRRTurnLog {
    int tid;
    char name[32];
    char op_detail[48];
    uint32_t quantum_used;
    uint32_t remaining_ticks;
    const char* status_str;
    struct DynRRTurnLog* next;
} DynRRTurnLog;

int thread_create_dynamic(const char* name, const char* op_detail, uint32_t burst_ticks, void (*entry)(void));
void thread_trace_crud_op(const char* module_tag, const char* op_name, const char* target_name, uint32_t burst_ticks);
void rr_dynamic_record_turn(int tid, const char* name, const char* op_detail, uint32_t quantum_used, uint32_t remaining_ticks, const char* status_str);
void cmd_threads_dynamic(void);
void cmd_demo_rr_dynamic(void);

#endif