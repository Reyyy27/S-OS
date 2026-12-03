#include "mart.h"

// ==========================================
// IDT & PIT (TIMER INTERRUPT UNTUK PREEMPTIVE SCHEDULER)
// ==========================================
struct idt_entry {
    uint16_t base_lo;
    uint16_t sel;
    uint8_t  always0;
    uint8_t  flags;
    uint16_t base_hi;
} __attribute__((packed));

struct idt_ptr {
    uint16_t limit;
    uint32_t base;
} __attribute__((packed));

static struct idt_entry idt[256];
static struct idt_ptr idtp;

extern void idt_load(uint32_t);
extern void irq0_stub(void);
extern void isr80_stub(void);

static void idt_set_gate(uint8_t num, uint32_t base, uint16_t sel, uint8_t flags) {
    idt[num].base_lo = (base & 0xFFFF);
    idt[num].base_hi = (base >> 16) & 0xFFFF;
    idt[num].sel     = sel;
    idt[num].always0 = 0;
    idt[num].flags   = flags;
}

static void pic_remap(void) {
    outb(0x20, 0x11);
    outb(0xA0, 0x11);
    outb(0x21, 0x20); // Master PIC vector offset 32 (0x20)
    outb(0xA1, 0x28); // Slave PIC vector offset 40 (0x28)
    outb(0x21, 0x04);
    outb(0xA1, 0x02);
    outb(0x21, 0x01);
    outb(0xA1, 0x01);
    outb(0x21, 0xFE); // Unmask hanya IRQ0 (Timer)
    outb(0xA1, 0xFF);
}

void idt_init(void) {
    idtp.limit = (sizeof(struct idt_entry) * 256) - 1;
    idtp.base  = (uint32_t)&idt;
    for (int i = 0; i < 256; i++) {
        idt_set_gate(i, 0, 0, 0);
    }
    pic_remap();
    idt_set_gate(32, (uint32_t)irq0_stub, 0x08, 0x8E);  // IRQ0 Timer
    idt_set_gate(0x80, (uint32_t)isr80_stub, 0x08, 0x8E); // Manual yield
    idt_load((uint32_t)&idtp);
}

void pit_init(uint32_t freq) {
    uint32_t divisor = 1193180 / freq;
    outb(0x43, 0x36);
    outb(0x40, (uint8_t)(divisor & 0xFF));
    outb(0x40, (uint8_t)((divisor >> 8) & 0xFF));
}

// ==========================================
// THREAD MANAGEMENT & ROUND-ROBIN SCHEDULER
// ==========================================
<<<<<<< Updated upstream
#define MAX_THREADS 8
#define RR_QUANTUM_TICKS 4
#define RR_DEMO_TASKS 4
#define RR_DEMO_HISTORY 32
#define THREAD_STATE_HISTORY 12
static TCB threads[MAX_THREADS];
static ThreadState state_history[MAX_THREADS][THREAD_STATE_HISTORY];
static uint8_t state_history_count[MAX_THREADS];
static int current_tid = 0;
static volatile uint32_t system_ticks = 0;
static uint32_t quantum_ticks = 0;
static bool rr_demo_active = false;
static volatile int rr_demo_finished;
static int rr_demo_tids[RR_DEMO_TASKS];
static volatile uint32_t rr_task_ticks[MAX_THREADS];
static uint32_t rr_history_tid[RR_DEMO_HISTORY];
static uint32_t rr_history_quantum[RR_DEMO_HISTORY];
static uint32_t rr_history_count = 0;
static uint32_t rr_dynamic_bursts[RR_DEMO_TASKS] = { 5, 8, 4, 10 };

static int rr_demo_index(int tid) {
    for (int i = 0; i < RR_DEMO_TASKS; i++) {
        if (rr_demo_tids[i] == tid) return i;
=======
#define RR_QUANTUM_TICKS 3          // 3 tick x 10 ms = 30 ms per giliran
#define THREAD_STATE_HISTORY 64
#define THREAD_TABLE_ROWS 5            // tabel "threads" paling banyak 5 baris
#define THREAD_COMPLETED_HISTORY THREAD_TABLE_ROWS   // thread TERMINATED terlama ditimpa yang baru
#define RR_TRACE_MAX 96
#define RR_TASK_COUNT 3             // Task A, B, C

static TCB threads[THREAD_MAX_THREADS];
static volatile ThreadState state_history[THREAD_MAX_THREADS][THREAD_STATE_HISTORY];
static volatile uint32_t    state_history_tick[THREAD_MAX_THREADS][THREAD_STATE_HISTORY];
static const char*          state_history_note[THREAD_MAX_THREADS][THREAD_STATE_HISTORY];
static volatile uint8_t state_history_count[THREAD_MAX_THREADS];
static volatile uint32_t thread_wake_ticks[THREAD_MAX_THREADS];
static const char timer_wait_reason[] = "timer";
static volatile int current_slot = 0;
static volatile uint32_t system_ticks = 0;
static uint32_t quantum_ticks = 0;
static const char* pending_note = NULL;

// Estimasi jumlah siklus CPU (TSC) per 1 tick PIT. Dipakai demo race condition
// agar "jendela" baca-ubah-tulis sebanding dengan kecepatan CPU mesin.
static volatile uint32_t tsc_per_tick = 2000000;
static uint32_t last_tsc = 0;

static inline uint32_t rdtsc32(void) {
    uint32_t lo;
    asm volatile("rdtsc" : "=a"(lo) : : "edx");
    return lo;
}

typedef struct {
    int tid;
    char name[24];
    char job_type[16];
    ThreadState state;
    uint32_t cpu_ticks;
    uint32_t turns;
    int result_code;
    bool has_result;
    ThreadState states[THREAD_STATE_HISTORY];
    uint32_t ticks[THREAD_STATE_HISTORY];
    const char* notes[THREAD_STATE_HISTORY];
    uint8_t state_count;
} ThreadHistoryRecord;

// Alasan sebuah giliran CPU berakhir (dicatat scheduler untuk Task A-C)
#define RR_END_PREEMPT 0   // quantum habis, dipaksa keluar oleh IRQ0 PIT
#define RR_END_DONE    1   // burst terpenuhi, thread_exit -> TERMINATED
#define RR_END_OTHER   2   // yield / menunggu (tidak dipakai Task A-C)

typedef struct {
    uint32_t start;    // tick saat task mulai mendapat CPU
    uint32_t tick;     // tick saat giliran berakhir
    int tid;
    uint32_t ran;      // jumlah tick CPU yang dipakai pada giliran ini
    uint8_t reason;
} RRTraceRecord;

static ThreadHistoryRecord completed_history[THREAD_COMPLETED_HISTORY];
static volatile uint32_t completed_history_next = 0;
static volatile uint32_t completed_history_count = 0;
static RRTraceRecord rr_trace_buf[RR_TRACE_MAX];
static volatile uint32_t rr_trace_count = 0;
static volatile bool rr_trace_on = false;
static uint32_t next_tid = 1;

// Identitas Task A-C (dipakai scheduler untuk merekam trace & oleh tampilan warna).
// Warna VGA: A = cyan terang (11), B = kuning (14), C = magenta terang (13).
static const uint8_t rr_colors[RR_TASK_COUNT]  = { 11, 14, 13 };
static const char    rr_letters[RR_TASK_COUNT] = { 'A', 'B', 'C' };
static int rr_tids[RR_TASK_COUNT] = { -1, -1, -1 };
static uint32_t turn_start_tick = 0;
static volatile uint32_t rr_burst[RR_TASK_COUNT];   // jatah tick tiap task A-C

static int rr_index_of_tid(int tid) {
    if (tid <= 0) return -1;
    for (int i = 0; i < RR_TASK_COUNT; i++) {
        if (rr_tids[i] == tid) return i;
    }
    return -1;
}

// Warna baris 'threads' berdasarkan job_type (RR_A / RR_B / RR_C); 0 = warna biasa.
static uint8_t rr_color_by_job(const char* job_type) {
    if (job_type[0] == 'R' && job_type[1] == 'R' && job_type[2] == '_') {
        for (int i = 0; i < RR_TASK_COUNT; i++) {
            if (job_type[3] == rr_letters[i] && job_type[4] == '\0') return rr_colors[i];
        }
    }
    return 0;
}

static uint32_t irq_save_disable(void) {
    uint32_t flags;
    asm volatile("pushfl; popl %0; cli" : "=r"(flags) : : "memory");
    return flags;
}

static void irq_restore(uint32_t flags) {
    if (flags & 0x200) asm volatile("sti" : : : "memory");
}

static bool copy_thread_text(char* destination, size_t capacity, const char* source) {
    if (!source || strlen(source) >= capacity) return false;
    strcpy(destination, source);
    return true;
}

static int find_thread_slot(int tid) {
    for (int slot = 0; slot < THREAD_MAX_THREADS; slot++) {
        if (threads[slot].name[0] && threads[slot].tid == tid) return slot;
>>>>>>> Stashed changes
    }
    return -1;
}

<<<<<<< Updated upstream
static void rr_record_quantum(int tid, uint32_t ticks) {
    if (rr_history_count < RR_DEMO_HISTORY) {
        rr_history_tid[rr_history_count] = (uint32_t)tid;
        rr_history_quantum[rr_history_count] = ticks;
        rr_history_count++;
=======
static void archive_thread_slot(int slot) {
    if (threads[slot].tid <= 0) return;

    uint32_t index = completed_history_next;
    ThreadHistoryRecord* record = &completed_history[index];
    record->tid = threads[slot].tid;
    copy_thread_text(record->name, sizeof(record->name), threads[slot].name);
    copy_thread_text(record->job_type, sizeof(record->job_type), threads[slot].job_type);
    record->state = THREAD_TERMINATED;
    record->cpu_ticks = threads[slot].cpu_ticks;
    record->turns = threads[slot].turns;
    record->result_code = threads[slot].result_code;
    record->has_result = threads[slot].has_result;
    record->state_count = state_history_count[slot];
    for (int i = 0; i < record->state_count; i++) {
        record->states[i] = state_history[slot][i];
        record->ticks[i]  = state_history_tick[slot][i];
        record->notes[i]  = state_history_note[slot][i];
>>>>>>> Stashed changes
    }
}

<<<<<<< Updated upstream
static void set_thread_state(int tid, ThreadState state) {
    if (tid < 0 || tid >= MAX_THREADS) return;
    if (threads[tid].state != state) {
        if (state_history_count[tid] >= THREAD_STATE_HISTORY) {
            for (int j = 1; j < THREAD_STATE_HISTORY; j++) {
                state_history[tid][j - 1] = state_history[tid][j];
            }
            state_history_count[tid] = THREAD_STATE_HISTORY - 1;
=======
// Catat perubahan status + waktu (tick) + alasan. Dipanggil hanya saat interrupt nonaktif.
static void set_thread_state_note(int slot, ThreadState state, const char* note) {
    if (slot < 0 || slot >= THREAD_MAX_THREADS) return;
    if (threads[slot].state == state) return;

    if (state_history_count[slot] >= THREAD_STATE_HISTORY) {
        for (int i = 1; i < THREAD_STATE_HISTORY; i++) {
            state_history[slot][i - 1]      = state_history[slot][i];
            state_history_tick[slot][i - 1] = state_history_tick[slot][i];
            state_history_note[slot][i - 1] = state_history_note[slot][i];
>>>>>>> Stashed changes
        }
        state_history[tid][state_history_count[tid]++] = state;
    }
<<<<<<< Updated upstream
    threads[tid].state = state;
=======
    uint8_t idx = state_history_count[slot]++;
    state_history[slot][idx]      = state;
    state_history_tick[slot][idx] = system_ticks;
    state_history_note[slot][idx] = note;
    threads[slot].state = state;
    if (state == THREAD_TERMINATED) archive_thread_slot(slot);
>>>>>>> Stashed changes
}

static void set_thread_state(int slot, ThreadState state) {
    const char* note = NULL;
    if (state == THREAD_WAITING) note = threads[slot].wait_reason;
    set_thread_state_note(slot, state, note);
}

static void thread_exit(void) {
    asm volatile("cli");
    set_thread_state(current_tid, THREAD_TERMINATED);
    threads[current_tid].active = false;
    asm volatile("sti");
    while (1) {
        thread_yield();
    }
}

void scheduler_init(void) {
<<<<<<< Updated upstream
    for (int i = 0; i < MAX_THREADS; i++) {
        threads[i].active = false;
        threads[i].state = THREAD_TERMINATED;
        state_history_count[i] = 0;
        threads[i].wait_reason = "-";
=======
    for (int slot = 0; slot < THREAD_MAX_THREADS; slot++) {
        threads[slot].tid = -1;
        threads[slot].name[0] = '\0';
        threads[slot].job_type[0] = '\0';
        threads[slot].active = false;
        threads[slot].state = THREAD_TERMINATED;
        threads[slot].cpu_ticks = 0;
        threads[slot].turns = 0;
        threads[slot].preempts = 0;
        threads[slot].context_entry = NULL;
        threads[slot].context_size = 0;
        threads[slot].result_code = 0;
        threads[slot].has_result = false;
        state_history_count[slot] = 0;
        thread_wake_ticks[slot] = 0;
        threads[slot].wait_reason = "-";
>>>>>>> Stashed changes
    }
    threads[0].tid = 0;
    strcpy(threads[0].name, "Shell_Utama");
    set_thread_state(0, THREAD_RUNNING);
    threads[0].active = true;
    threads[0].wait_reason = "-";
    current_tid = 0;
    quantum_ticks = 0;
<<<<<<< Updated upstream
}

int thread_create(const char* name, void (*entry)(void)) {
    asm volatile("cli");
=======
    completed_history_next = 0;
    completed_history_count = 0;
    rr_trace_count = 0;
    rr_trace_on = false;
    set_thread_state_note(0, THREAD_RUNNING, "shell boot");
}

static int thread_create_internal(const char* name, const char* job_type,
                                  void (*entry)(void), ThreadContextEntry context_entry,
                                  const void* context, size_t context_size) {
    if ((!entry && !context_entry) || !name || !job_type ||
        strlen(name) >= sizeof(threads[0].name) ||
        strlen(job_type) >= sizeof(threads[0].job_type) ||
        context_size > THREAD_CONTEXT_SIZE || (context_size > 0 && !context)) {
        return -1;
    }

    uint32_t flags = irq_save_disable();
>>>>>>> Stashed changes
    int slot = -1;
    for (int i = 1; i < MAX_THREADS; i++) {
        if (!threads[i].active && threads[i].state == THREAD_TERMINATED) {
            slot = i;
            break;
        }
    }
    if (slot == -1) {
        asm volatile("sti");
        return -1;
    }

    threads[slot].tid = slot;
    strcpy(threads[slot].name, name);
    state_history_count[slot] = 0;
<<<<<<< Updated upstream
    set_thread_state(slot, THREAD_NEW);
    threads[slot].wait_reason = "-";
=======
    thread_wake_ticks[slot] = 0;
    threads[slot].cpu_ticks = 0;
    threads[slot].turns = 0;
    threads[slot].preempts = 0;
    threads[slot].context_entry = context_entry;
    threads[slot].context_size = (uint32_t)context_size;
    threads[slot].result_code = 0;
    threads[slot].has_result = context_entry != NULL;
    threads[slot].wait_reason = "-";
    for (size_t i = 0; i < THREAD_CONTEXT_SIZE / sizeof(uint32_t); i++) {
        threads[slot].context_words[i] = 0;
    }
    for (size_t i = 0; i < context_size; i++) {
        ((uint8_t*)threads[slot].context_words)[i] = ((const uint8_t*)context)[i];
    }
    set_thread_state_note(slot, THREAD_NEW, "thread dibuat");
>>>>>>> Stashed changes

    uint32_t* sp = (uint32_t*)(threads[slot].stack + sizeof(threads[slot].stack));
    *(--sp) = (uint32_t)thread_exit;
    *(--sp) = 0x00000202;
    *(--sp) = 0x08;
<<<<<<< Updated upstream
    *(--sp) = (uint32_t)entry;

    for (int r = 0; r < 8; r++) {
        *(--sp) = 0;
=======
    *(--sp) = (uint32_t)start;
    for (int i = 0; i < 8; i++) *(--sp) = 0;
    threads[slot].esp = (uint32_t)sp;
    set_thread_state_note(slot, THREAD_READY, "masuk ready queue");
    threads[slot].active = true;
    int tid = threads[slot].tid;
    irq_restore(flags);
    return tid;
}

int thread_create(const char* name, void (*entry)(void)) {
    return thread_create_internal(name, "KERNEL", entry, NULL, NULL, 0);
}

int thread_create_with_context(const char* name, const char* job_type,
                               ThreadContextEntry entry, const void* context, size_t context_size) {
    if (!entry) return -1;
    return thread_create_internal(name, job_type, NULL, entry, context, context_size);
}

int thread_available_slots(void) {
    uint32_t flags = irq_save_disable();
    int available = 0;
    for (int i = 1; i < THREAD_MAX_THREADS; i++) {
        if (!threads[i].active && threads[i].state == THREAD_TERMINATED) available++;
    }
    irq_restore(flags);
    return available;
}

bool thread_join(int tid, void* context_out, size_t context_size) {
    if ((context_out && context_size > THREAD_CONTEXT_SIZE) || (!context_out && context_size != 0)) {
        return false;
>>>>>>> Stashed changes
    }

    threads[slot].esp = (uint32_t)sp;
    set_thread_state(slot, THREAD_READY);
    threads[slot].active = true;
    asm volatile("sti");
    return slot;
}

// Inti Round Robin: pilih thread READY berikutnya secara melingkar.
static uint32_t schedule_next(uint32_t old_esp) {
<<<<<<< Updated upstream
    threads[current_tid].esp = old_esp;
    if (threads[current_tid].state == THREAD_RUNNING) {
        set_thread_state(current_tid, THREAD_READY);
=======
    const char* note = pending_note;
    pending_note = NULL;

    // Rekam akhir giliran CPU milik Task A-C (untuk tabel urutan pada perintah 'rr').
    if (rr_trace_on && rr_trace_count < RR_TRACE_MAX) {
        int idx = rr_index_of_tid(threads[current_slot].tid);
        if (idx >= 0) {
            RRTraceRecord* r = &rr_trace_buf[rr_trace_count++];
            r->start = turn_start_tick;
            r->tick = system_ticks;
            r->tid = threads[current_slot].tid;
            r->ran = quantum_ticks;
            if (!threads[current_slot].active || threads[current_slot].state == THREAD_TERMINATED)
                r->reason = RR_END_DONE;
            else if (note)
                r->reason = RR_END_PREEMPT;
            else
                r->reason = RR_END_OTHER;
        }
    }

    threads[current_slot].esp = old_esp;
    if (threads[current_slot].state == THREAD_RUNNING) {
        set_thread_state_note(current_slot, THREAD_READY, note ? note : "yield (melepas CPU)");
>>>>>>> Stashed changes
    }

    int next = current_tid;
    for (int i = 1; i <= MAX_THREADS; i++) {
        int idx = (current_tid + i) % MAX_THREADS;
        if (threads[idx].active && threads[idx].state == THREAD_READY) {
            next = idx;
            break;
        }
    }

<<<<<<< Updated upstream
    current_tid = next;
    set_thread_state(current_tid, THREAD_RUNNING);
    quantum_ticks = 0;
    return threads[current_tid].esp;
}

// IRQ0: satu tick PIT = 10 ms. Thread diberi quantum tetap 3 tick (30 ms).
=======
    current_slot = next;
    set_thread_state_note(current_slot, THREAD_RUNNING, "dispatcher memberi CPU");
    threads[current_slot].turns++;
    quantum_ticks = 0;
    turn_start_tick = system_ticks;
    return threads[current_slot].esp;
}

static void wake_sleeping_threads(void) {
    for (int slot = 1; slot < THREAD_MAX_THREADS; slot++) {
        if (threads[slot].active && threads[slot].state == THREAD_WAITING &&
            threads[slot].wait_reason == timer_wait_reason &&
            (int32_t)(system_ticks - thread_wake_ticks[slot]) >= 0) {
            set_thread_state_note(slot, THREAD_READY, "timer habis, bangun");
            threads[slot].wait_reason = "-";
        }
    }
}

// Dipanggil dari IRQ0 (irq0_stub di boot.asm) setiap 10 ms.
>>>>>>> Stashed changes
uint32_t timer_handler_c(uint32_t old_esp) {
    system_ticks++;

    // Kalibrasi kasar: berapa siklus CPU per tick PIT (rata-rata bergerak).
    uint32_t now = rdtsc32();
    uint32_t delta = now - last_tsc;
    last_tsc = now;
    if (delta > 10000 && delta < 400000000U) {
        tsc_per_tick = tsc_per_tick - (tsc_per_tick >> 2) + (delta >> 2);
    }

    outb(0x20, 0x20);

    int demo_index = rr_demo_active ? rr_demo_index(current_tid) : -1;
    uint32_t quantum_limit = RR_QUANTUM_TICKS;
    quantum_ticks++;
<<<<<<< Updated upstream
    if (demo_index >= 0) {
        rr_task_ticks[current_tid]++;
        if (rr_task_ticks[current_tid] >= rr_dynamic_bursts[demo_index]) {
            rr_record_quantum(current_tid, quantum_ticks);
            set_thread_state(current_tid, THREAD_TERMINATED);
            threads[current_tid].active = false;
            rr_demo_finished++;
            return schedule_next(old_esp);
        }
    }
    if (quantum_ticks < quantum_limit && threads[current_tid].active &&
        threads[current_tid].state == THREAD_RUNNING) {
        threads[current_tid].esp = old_esp;
        return old_esp;
    }

    if (demo_index >= 0) {
        rr_record_quantum(current_tid, quantum_ticks);
    }
=======
    if (quantum_ticks < RR_QUANTUM_TICKS) {
        threads[current_slot].esp = old_esp;
        return old_esp;
    }

    // Task A-C yang jatahnya sudah terpenuhi dibiarkan selesai sendiri (TERMINATED),
    // supaya jatah yang habis tepat di batas kuantum tidak memakai giliran kosong.
    if (rr_trace_on) {
        int ri = rr_index_of_tid(threads[current_slot].tid);
        if (ri >= 0 && threads[current_slot].cpu_ticks >= rr_burst[ri]) {
            threads[current_slot].esp = old_esp;
            return old_esp;
        }
    }

    // Kuantum habis -> PREEMPT paksa, thread tidak diminta melepas CPU.
    threads[current_slot].preempts++;
    pending_note = "kuantum habis (preempt PIT)";
>>>>>>> Stashed changes
    return schedule_next(old_esp);
}

uint32_t yield_handler_c(uint32_t old_esp) {
    return schedule_next(old_esp);
}

void thread_yield(void) {
    asm volatile("int $0x80");
}

void thread_sleep_ticks(int ticks) {
    uint32_t eflags;
    asm volatile("pushfl; popl %0" : "=r"(eflags));
    if ((eflags & 0x200) == 0) {
        return;
    }
    uint32_t target = system_ticks + (uint32_t)ticks;
    while (system_ticks < target) {
        thread_yield();
    }
}

<<<<<<< Updated upstream
static const char* state_to_str(ThreadState s) {
    switch (s) {
=======
// ==========================================
// TAMPILAN: HELPER CETAK
// ==========================================
static const char* state_to_str(ThreadState state) {
    switch (state) {
>>>>>>> Stashed changes
        case THREAD_NEW: return "NEW";
        case THREAD_READY: return "READY";
        case THREAD_RUNNING: return "RUNNING";
        case THREAD_WAITING: return "WAITING";
        case THREAD_TERMINATED: return "TERMINATED";
        default: return "UNKNOWN";
    }
}

<<<<<<< Updated upstream
void cmd_threads(void) {
    kprint("=== DAFTAR KERNEL THREAD (ROUND-ROBIN SCHEDULER) ===\n");
    kprint("TID | NAMA THREAD          | STATUS     | KETERANGAN\n");
    kprint("----+----------------------+------------+--------------------\n");
    for (int i = 0; i < MAX_THREADS; i++) {
        if (threads[i].active || (threads[i].name[0] != '\0' && threads[i].state != THREAD_TERMINATED)) {
            kprint(" "); kprint_int(threads[i].tid); kprint("  | ");
            kprint(threads[i].name);
            int pad = 20 - (int)strlen(threads[i].name);
            while (pad-- > 0) kprint(" ");
            kprint(" | ");
            kprint(state_to_str(threads[i].state));
            pad = 10 - (int)strlen(state_to_str(threads[i].state));
            while (pad-- > 0) kprint(" ");
            kprint(" | ");
            kprint(threads[i].wait_reason);
            kprint("\n");
            kprint("     Siklus: ");
            if (state_history_count[i] == 0) {
                kprint(state_to_str(threads[i].state));
            } else {
                for (int j = 0; j < state_history_count[i]; j++) {
                    if (j > 0) kprint(" -> ");
                    kprint(state_to_str(state_history[i][j]));
                }
            }
            kprint("\n");
        }
    }
=======
static void uint_to_str(uint32_t v, char* out) {
    char tmp[12];
    int n = 0;
    if (v == 0) tmp[n++] = '0';
    while (v > 0) { tmp[n++] = (char)('0' + v % 10); v /= 10; }
    int o = 0;
    while (n > 0) out[o++] = tmp[--n];
    out[o] = '\0';
}

static void kprint_uint(uint32_t v) {
    char buf[12];
    uint_to_str(v, buf);
    kprint(buf);
}

// Kumpulkan token siklus status: "NEW", "READY", ... Riwayat panjang (mis. Task A-C)
// diringkas jadi: 2 awal, "..(Nx)..", 2 akhir. Status AKHIR selalu ikut ditampilkan.
// Return: jumlah token (maks 8).
static int build_cycle_tokens(const char** tok, char* ellipsis, size_t ecap,
                              const volatile ThreadState* states, uint8_t count,
                              ThreadState current) {
    int n = 0;
    if (count == 0) {
        tok[n++] = state_to_str(current);
    } else if (count <= 8) {
        for (int i = 0; i < count; i++) tok[n++] = state_to_str(states[i]);
    } else {
        char num[12];
        uint_to_str((uint32_t)(count - 4), num);
        size_t e = 0;
        const char* parts[3] = { "..(", num, "x).." };
        for (int p = 0; p < 3; p++)
            for (const char* q = parts[p]; *q && e + 1 < ecap; q++) ellipsis[e++] = *q;
        ellipsis[e] = '\0';
        tok[n++] = state_to_str(states[0]);
        tok[n++] = state_to_str(states[1]);
        tok[n++] = ellipsis;
        tok[n++] = state_to_str(states[count - 2]);
        tok[n++] = state_to_str(states[count - 1]);
    }
    return n;
}

// Lebar kolom tabel threads: TID | NAMA | STATUS | JENIS | TICK | GIL | HASIL
static const int TH_W[7] = { 3, 14, 10, 8, 5, 4, 5 };
#define TH_INNER 67   // lebar baris "Siklus" (jumlah lebar kolom + pemisah - 2)

static void print_thread_row(int tid, const char* name, const char* job_type,
                             ThreadState state, uint32_t cpu_ticks, uint32_t turns,
                             bool has_result, int result_code,
                             const volatile ThreadState* states, uint8_t state_count) {
    uint8_t row_color = rr_color_by_job(job_type);
    if (row_color) term_set_color(row_color, 0);
    tbl_cell_int(tid, TH_W[0]);
    tbl_cell(name, TH_W[1], false);
    tbl_cell(state_to_str(state), TH_W[2], false);
    tbl_cell(job_type, TH_W[3], false);
    tbl_cell_int((int)cpu_ticks, TH_W[4]);
    tbl_cell_int((int)turns, TH_W[5]);
    tbl_cell(!has_result ? "-" : (result_code ? "OK" : "FAIL"), TH_W[6], false);
    tbl_end();

    // Baris siklus: dipecah ke baris berikutnya bila terlalu panjang (TIDAK dipotong),
    // sehingga status terakhir (mis. TERMINATED) selalu terlihat.
    const char* tok[8];
    char ellipsis[20];
    int nt = build_cycle_tokens(tok, ellipsis, sizeof(ellipsis), states, state_count, state);
    char line[100];
    size_t n = 0;
    const char* prefix = "Siklus: ";
    for (const char* p = prefix; *p; p++) line[n++] = *p;
    line[n] = '\0';
    for (int i = 0; i < nt; i++) {
        size_t tlen = strlen(tok[i]);
        size_t need = (i > 0 ? 3 : 0) + tlen;       // " > " + token
        if (i > 0 && n + need > TH_INNER) {
            tbl_cell(line, TH_INNER, false);        // cetak baris penuh
            tbl_end();
            n = 0;
            for (int k = 0; k < 8; k++) line[n++] = ' ';   // indent sejajar setelah "Siklus: "
            line[n++] = '>'; line[n++] = ' ';
            line[n] = '\0';
        } else if (i > 0) {
            line[n++] = ' '; line[n++] = '>'; line[n++] = ' ';
        }
        for (const char* p = tok[i]; *p && n + 1 < sizeof(line); p++) line[n++] = *p;
        line[n] = '\0';
    }
    tbl_cell(line, TH_INNER, false);
    tbl_end();
    if (row_color) term_set_color(15, 0);
}

// Tabel thread: paling banyak THREAD_TABLE_ROWS (5) baris.
// Thread yang masih hidup selalu ditampilkan lebih dulu; sisa baris diisi riwayat
// TERMINATED terbaru. Saat task baru dibuat, riwayat TERMINATED terlama ditimpa.
void cmd_threads(void) {
    kprint("=== KERNEL THREADS ===\n");
    tbl_border(TH_W, 7);
    tbl_cell("TID", TH_W[0], true); tbl_cell("NAMA", TH_W[1], false);
    tbl_cell("STATUS", TH_W[2], false); tbl_cell("JENIS", TH_W[3], false);
    tbl_cell("TICK", TH_W[4], true); tbl_cell("GIL", TH_W[5], true);
    tbl_cell("HASIL", TH_W[6], false); tbl_end();
    tbl_border(TH_W, 7);

    int shown = 0;
    int hidden = 0;
    for (int slot = 0; slot < THREAD_MAX_THREADS; slot++) {
        if (threads[slot].name[0] && (threads[slot].active || threads[slot].state != THREAD_TERMINATED)) {
            if (shown >= THREAD_TABLE_ROWS) { hidden++; continue; }
            print_thread_row(threads[slot].tid, threads[slot].name, threads[slot].job_type,
                             threads[slot].state, threads[slot].cpu_ticks, threads[slot].turns,
                             threads[slot].has_result, threads[slot].result_code,
                             state_history[slot], state_history_count[slot]);
            tbl_border(TH_W, 7);
            shown++;
        }
    }
    for (uint32_t offset = 0; offset < completed_history_count; offset++) {
        if (shown >= THREAD_TABLE_ROWS) { hidden++; continue; }
        uint32_t index = (completed_history_next + THREAD_COMPLETED_HISTORY - 1 - offset) %
                         THREAD_COMPLETED_HISTORY;
        ThreadHistoryRecord* record = &completed_history[index];
        print_thread_row(record->tid, record->name, record->job_type, record->state,
                         record->cpu_ticks, record->turns, record->has_result,
                         record->result_code, record->states, record->state_count);
        tbl_border(TH_W, 7);
        shown++;
    }
    if (shown == 0) kprint("(belum ada thread)\n");
    kprint("GIL = berapa kali thread mendapat giliran CPU.");
    if (hidden > 0) { kprint(" ("); kprint_uint((uint32_t)hidden); kprint(" baris lain disembunyikan)"); }
    kprint("\n");
>>>>>>> Stashed changes
}

// ==========================================
// MUTEX SYNCHRONIZATION (Syarat 4 & 5)
// ==========================================
void mutex_init(Mutex* m, const char* name) {
    m->locked = 0;
    m->owner_tid = -1;
    m->name = name;
}

void mutex_lock(Mutex* m) {
    while (1) {
        asm volatile("cli");
        if (m->locked == 0) {
            m->locked = 1;
<<<<<<< Updated upstream
            m->owner_tid = current_tid;
            set_thread_state(current_tid, THREAD_RUNNING);
            threads[current_tid].wait_reason = "-";
            asm volatile("sti");
            return;
        }
        set_thread_state(current_tid, THREAD_WAITING);
        threads[current_tid].wait_reason = m->name;
        asm volatile("sti");
=======
            m->owner_tid = threads[current_slot].tid;
            if (threads[current_slot].state == THREAD_WAITING) {
                set_thread_state_note(current_slot, THREAD_RUNNING, "mutex didapat");
            }
            threads[current_slot].wait_reason = "-";
            irq_restore(flags);
            return;
        }
        threads[current_slot].wait_reason = m->name;
        set_thread_state(current_slot, THREAD_WAITING);
        irq_restore(flags);
>>>>>>> Stashed changes
        thread_yield();
    }
}

void mutex_unlock(Mutex* m) {
    asm volatile("cli");
    if (m->owner_tid == current_tid) {
        m->locked = 0;
        m->owner_tid = -1;
<<<<<<< Updated upstream
    }
    for (int i = 0; i < MAX_THREADS; i++) {
        if (threads[i].active && threads[i].state == THREAD_WAITING &&
            threads[i].wait_reason == m->name) {
            set_thread_state(i, THREAD_READY);
            threads[i].wait_reason = "-";
=======
        released = true;
    }
    if (released) {
        for (int i = 0; i < THREAD_MAX_THREADS; i++) {
            if (threads[i].active && threads[i].state == THREAD_WAITING &&
                threads[i].wait_reason == m->name) {
                set_thread_state_note(i, THREAD_READY, "mutex dilepas, bangun");
                threads[i].wait_reason = "-";
            }
>>>>>>> Stashed changes
        }
    }
    asm volatile("sti");
}

// ==========================================
// ROUND ROBIN: TASK A, B, C (Syarat 2 & 3)
// Dibuat oleh perintah 'rr'. Ketiganya CPU-bound dan TIDAK pernah memanggil yield:
// perpindahan CPU murni dipaksa timer PIT (preemptive, quantum 3 tick). Tiap task
// punya jatah tick (burst); setiap giliran jatah itu DIKURANGI sesuai tick CPU yang
// benar-benar dipakai (dicatat scheduler). Jatah 0 -> task selesai -> TERMINATED.
// ==========================================
#define RR_BURST_MIN 1
#define RR_BURST_MAX 60

static const char* const rr_names[RR_TASK_COUNT] = { "Task_A_Akar", "Task_B_Prima", "Task_C_Fibo" };
static const char* const rr_jobs[RR_TASK_COUNT]  = { "RR_A", "RR_B", "RR_C" };
static const uint32_t rr_defaults[RR_TASK_COUNT] = { 8, 14, 5 };
static const uint32_t rr_expected[RR_TASK_COUNT] = { 31622, 303, 102334155 };

static volatile uint32_t rr_result[RR_TASK_COUNT];

static void rr_print_result(int i) {
    uint32_t v = rr_result[i];
    if (v == 0) { kprint("-"); return; }
    if (i == 0) {
        kprint_uint(v / 1000);
        kprint(".");
        uint32_t frac = v % 1000;
        if (frac < 100) kprint("0");
        if (frac < 10) kprint("0");
        kprint_uint(frac);
    } else {
        kprint_uint(v);
    }
}

// Cetak teks dengan warna task, lalu kembalikan ke putih.
static void rr_print_colored(int idx, const char* text) {
    term_set_color(rr_colors[idx], 0);
    kprint(text);
    term_set_color(15, 0);
}

<<<<<<< Updated upstream
        int temp = shared_stok_promo;
        if (i % 5 == 0) {
            rr_dynamic_record_turn(current_tid, threads[current_tid].name,
                                   "RMW_YIELD:stok_promo", 1, 2, "READY");
            thread_yield();
        }
        shared_stok_promo = temp - 1;
=======
// Satu "ronde" pekerjaan nyata. Hasil selalu sama; bila context switch merusak register
// atau stack, hasil akhir akan salah (dicek saat kesimpulan).
static void rr_compute_round(int idx) {
    if (idx == 0) {
        // Task A: akar kuadrat 1000 (Newton-Raphson, bilangan bulat skala 1000) -> 31.622
        uint32_t n = 1000u * 1000000u;
        uint32_t x = n;
        for (;;) {
            uint32_t next = (x + n / x) / 2;
            if (next >= x) break;
            x = next;
        }
        rr_result[0] = x;
    } else if (idx == 1) {
        // Task B: banyaknya bilangan prima <= 2000 (trial division) -> 303
        uint32_t count = 0;
        for (uint32_t n = 2; n <= 2000; n++) {
            bool prime = true;
            for (uint32_t d = 2; d * d <= n; d++) {
                if (n % d == 0) { prime = false; break; }
            }
            if (prime) count++;
        }
        rr_result[1] = count;
    } else {
        // Task C: Fibonacci ke-40 secara iteratif -> 102334155
        uint32_t a = 0, b = 1;
        for (int i = 0; i < 40; i++) {
            uint32_t t = a + b;
            a = b;
            b = t;
        }
        rr_result[2] = a;
    }
}
>>>>>>> Stashed changes

// Badan task: terus menghitung selama CPU yang terpakai (cpu_ticks) belum mencapai
// burst. Task TIDAK mencetak apa pun dan TIDAK yield; ia hanya bekerja sampai timer
// memaksanya berhenti. Setelah burst terpenuhi fungsi return -> thread_exit() -> TERMINATED.
static void rr_task_body(int idx) {
    TCB* me = &threads[current_slot];
    while (me->cpu_ticks < rr_burst[idx]) {
        rr_compute_round(idx);
    }
}

static void rr_task_a(void) { rr_task_body(0); }
static void rr_task_b(void) { rr_task_body(1); }
static void rr_task_c(void) { rr_task_body(2); }

<<<<<<< Updated upstream
    kprint(use_mutex ? "[TEST RACE - DENGAN MUTEX] " : "[TEST RACE - TANPA MUTEX] ");
    kprint("Stok awal = 1000. Kasir 1 & Kasir 2 masing-masing potong 500...\n");

    thread_create("Kasir_1_Race", worker_kasir_race);
    thread_create("Kasir_2_Race", worker_kasir_race);
=======
// Cetak urutan huruf task, tiap huruf diberi warna masing-masing.
static void rr_print_sequence(const uint8_t* seq, int n) {
    for (int i = 0; i < n; i++) {
        char l[2] = { rr_letters[seq[i]], '\0' };
        rr_print_colored(seq[i], l);
        if (i + 1 < n) kprint(" > ");
    }
    kprint("\n");
}

static void rr_print_intro(const uint32_t burst[]) {
    kprint("=== ROUND ROBIN (RR) - PENJADWALAN PREEMPTIVE ===\n");
    kprint("Ada 3 task. Ketiganya kernel thread sungguhan yang berebut CPU:\n");
    rr_print_colored(0, " Task A : menghitung akar kuadrat 1000\n");
    rr_print_colored(1, " Task B : menghitung banyak bilangan prima <= 2000\n");
    rr_print_colored(2, " Task C : menghitung bilangan Fibonacci ke-40\n");
    kprint("Tiap task punya JATAH TICK (1 tick = 10 ms): ");
    for (int i = 0; i < RR_TASK_COUNT; i++) {
        char text[16];
        char* o = text;
        *o++ = rr_letters[i]; *o++ = '=';
        char num[12];
        uint_to_str(burst[i], num);
        for (char* q = num; *q; q++) *o++ = *q;
        *o++ = ' '; *o = '\0';
        rr_print_colored(i, text);
    }
    kprint("\nAturan main:\n");
    kprint(" - Satu giliran paling lama 3 tick (kuantum).\n");
    kprint(" - Setelah 3 tick, timer (IRQ0) MEMAKSA task berhenti (PREEMPT), walau\n");
    kprint("   belum selesai. Task tidak pernah minta berhenti sendiri.\n");
    kprint(" - CPU pindah ke task berikutnya (context switch), urutan A -> B -> C.\n");
    kprint(" - Tiap giliran, jatah task DIKURANGI tick yang dipakai. Jatah 0 = selesai.\n");
}

static bool rr_parse_burst(const char* text, uint32_t* out) {
    if (!text || !text[0]) return false;
    uint32_t v = 0;
    for (size_t i = 0; text[i]; i++) {
        if (text[i] < '0' || text[i] > '9') return false;
        v = v * 10 + (uint32_t)(text[i] - '0');
        if (v > RR_BURST_MAX) return false;
    }
    if (v < RR_BURST_MIN) return false;
    *out = v;
    return true;
}

// Tampilkan pengurangan jatah tick per giliran (diambil dari catatan scheduler).
// Return: jumlah giliran yang berakhir karena PREEMPT lewat *preempts.
static void rr_report_countdown(uint32_t count, const uint32_t burst[],
                                uint32_t* total_turns, uint32_t* preempts,
                                uint8_t done_order[], int* done_n) {
    // Kolom: RND | TASK | SISA AWAL | DIPAKAI | SISA AKHIR | KETERANGAN
    static const int W[6] = { 3, 4, 9, 7, 10, 22 };
    kprint("\n=== JATAH TICK DIKURANGI BERGANTIAN (dicatat scheduler) ===\n");
    tbl_border(W, 6);
    tbl_cell("RND", W[0], true); tbl_cell("TASK", W[1], false);
    tbl_cell("SISA AWAL", W[2], true); tbl_cell("DIPAKAI", W[3], true);
    tbl_cell("SISA AKHIR", W[4], true); tbl_cell("KETERANGAN", W[5], false);
    tbl_end();
    tbl_border(W, 6);

    uint32_t rem[RR_TASK_COUNT];
    for (int i = 0; i < RR_TASK_COUNT; i++) rem[i] = burst[i];

    int prev = RR_TASK_COUNT;      // penanda awal putaran
    uint32_t round = 0;
    bool printed_any = false;
    *total_turns = 0;
    *preempts = 0;
    *done_n = 0;

    for (uint32_t k = 0; k < count; k++) {
        RRTraceRecord* r = &rr_trace_buf[k];
        int idx = rr_index_of_tid(r->tid);
        if (idx < 0) continue;

        bool new_round = (idx <= prev);   // kembali ke awal antrian = putaran baru
        if (new_round) {
            round++;
            if (printed_any) tbl_border(W, 6);
        }
        prev = idx;

        uint32_t before = rem[idx];
        uint32_t used = r->ran;
        if (r->reason == RR_END_DONE && used > before) used = before;
        uint32_t after = (before > used) ? before - used : 0;
        if (r->reason == RR_END_DONE) after = 0;
        rem[idx] = after;
        (*total_turns)++;

        term_set_color(rr_colors[idx], 0);
        if (new_round) tbl_cell_int((int)round, W[0]); else tbl_cell("", W[0], true);
        {
            char l[2] = { rr_letters[idx], '\0' };
            tbl_cell(l, W[1], false);
        }
        tbl_cell_int((int)before, W[2]);
        tbl_cell_int((int)used, W[3]);
        tbl_cell_int((int)after, W[4]);
        if (r->reason == RR_END_DONE) {
            tbl_cell("SELESAI (TERMINATED)", W[5], false);
            if (*done_n < RR_TASK_COUNT) done_order[(*done_n)++] = (uint8_t)idx;
        } else {
            tbl_cell("di-PREEMPT timer", W[5], false);
            (*preempts)++;
        }
        tbl_end();
        term_set_color(15, 0);
        printed_any = true;
    }
    tbl_border(W, 6);
}
>>>>>>> Stashed changes

static void rr_print_conclusion(uint32_t total_turns, uint32_t preempts,
                                const uint8_t done_order[], int done_n) {
    bool all_ok = true;
    for (int i = 0; i < RR_TASK_COUNT; i++) {
        if (rr_result[i] != rr_expected[i]) all_ok = false;
    }

    kprint("\n=== KESIMPULAN (bahasa sederhana) ===\n");
    kprint("1. CPU cuma satu, jadi ketiga task dipakai BERGANTIAN: A, lalu B, lalu C,\n");
    kprint("   diulang terus. Total ada "); kprint_uint(total_turns); kprint(" giliran.\n");
    kprint("2. "); kprint_uint(preempts);
    kprint(" giliran dihentikan PAKSA oleh timer karena 3 tick habis (preemptive).\n");
    kprint("   Task tidak mengalah sendiri; kernel yang mengambil CPU-nya.\n");
    kprint("3. Tiap giliran jatah tick berkurang sampai 0. Urutan selesai: ");
    rr_print_sequence(done_order, done_n);
    kprint("   Task yang jatahnya kecil selesai lebih dulu; task besar tidak bisa\n");
    kprint("   menguasai CPU terus-menerus (adil).\n");
    kprint("4. Hasil hitungan: ");
    for (int i = 0; i < RR_TASK_COUNT; i++) {
        char l[4] = { rr_letters[i], '=', '\0' };
        term_set_color(rr_colors[i], 0);
        kprint(l);
        rr_print_result(i);
        kprint(rr_result[i] == rr_expected[i] ? " (benar)  " : " (SALAH)  ");
        term_set_color(15, 0);
    }
    kprint("\n");
    if (all_ok) {
        term_set_color(10, 0);
        kprint("   Semua benar -> data tiap task aman walau CPU berpindah-pindah.\n");
    } else {
        term_set_color(12, 0);
        kprint("   Ada hasil salah -> context switch merusak data task!\n");
    }
    term_set_color(10, 0);
    kprint("[OK] Task A, B, C TERMINATED. Ketik 'threads' untuk melihat status & siklusnya.\n");
    term_set_color(15, 0);
}

<<<<<<< Updated upstream
// ==========================================
// DEMO ROUND-ROBIN TERLIHAT DI LAYAR
// ==========================================
static volatile int rr_demo_stop;

static void rr_demo_worker(void) {
    volatile uint32_t work = 0;
    while (!rr_demo_stop) work++;
    rr_demo_finished++;
}

static void rr_task_a(void) { rr_demo_worker(); }
static void rr_task_b(void) { rr_demo_worker(); }
static void rr_task_c(void) { rr_demo_worker(); }
static void rr_task_d(void) { rr_demo_worker(); }

void cmd_demo_round_robin(void) {
    static const char* names[] = { "Task_A", "Task_B", "Task_C", "Task_D" };
    static const char* labels[] = { "A", "B", "C", "D" };
    static void (*entries[])(void) = { rr_task_a, rr_task_b, rr_task_c, rr_task_d };
    int created = 0;
    rr_demo_stop = 0;
    rr_demo_finished = 0;
    rr_demo_active = false;
    rr_history_count = 0;
    for (int i = 0; i < MAX_THREADS; i++) {
        rr_task_ticks[i] = 0;
    }
    for (int i = 0; i < RR_DEMO_TASKS; i++) rr_demo_tids[i] = -1;

    kprint("[DEMO ROUND-ROBIN] Quantum tetap 3 tick; kebutuhan CPU: A=5, B=8, C=4, D=10 tick.\n");
    for (int i = 0; i < 4; i++) {
        int tid = thread_create(names[i], entries[i]);
        if (tid < 0) {
            rr_demo_stop = 1;
            kprint("[DEMO] Slot thread tidak cukup; menghentikan task yang sudah dibuat.\n");
            break;
        }
        rr_demo_tids[i] = tid;
        created++;
    }
    if (created == RR_DEMO_TASKS) rr_demo_active = true;
    while (rr_demo_finished < created) thread_yield();
    rr_demo_active = false;

    kprint("\n=== HISTORI ROUND-ROBIN (sisa CPU dalam tick) ===\n");
    uint32_t remaining[RR_DEMO_TASKS];
    for (int i = 0; i < RR_DEMO_TASKS; i++) remaining[i] = rr_dynamic_bursts[i];
    for (uint32_t i = 0; i < rr_history_count; i++) {
        int task = -1;
        for (int j = 0; j < RR_DEMO_TASKS; j++) {
            if (rr_demo_tids[j] == (int)rr_history_tid[i]) task = j;
        }
        if (task >= 0) {
            if (rr_history_quantum[i] >= remaining[task]) remaining[task] = 0;
            else remaining[task] -= rr_history_quantum[i];
            kprint("Giliran "); kprint_int((int)i + 1);
            kprint(": Task_"); kprint(labels[task]);
            kprint(" memakai "); kprint_int((int)rr_history_quantum[i]);
            kprint(" tick; sisa "); kprint_int((int)remaining[task]);
            kprint(" tick; status ");
            kprint(remaining[task] == 0 ? "TERMINATED\n" : "READY\n");
=======
static void rr_run(const uint32_t burst[RR_TASK_COUNT]) {
    rr_print_intro(burst);

    for (int i = 0; i < RR_TASK_COUNT; i++) {
        rr_burst[i] = burst[i];
        rr_result[i] = 0;
    }

    // Buat ketiga thread dengan interrupt mati supaya masuk antrian READY bersamaan
    // (urutan A, B, C) sebelum scheduler sempat memberi CPU ke salah satunya.
    void (*entries[RR_TASK_COUNT])(void) = { rr_task_a, rr_task_b, rr_task_c };
    int tids[RR_TASK_COUNT];
    bool ok = true;
    kprint("\nMenjalankan...\n");
    uint32_t flags = irq_save_disable();
    rr_trace_count = 0;
    for (int i = 0; i < RR_TASK_COUNT; i++) {
        tids[i] = thread_create_internal(rr_names[i], rr_jobs[i], entries[i], NULL, NULL, 0);
        rr_tids[i] = tids[i];
        if (tids[i] < 0) ok = false;
    }
    if (!ok) {
        for (int i = 0; i < RR_TASK_COUNT; i++) rr_burst[i] = 0;  // yang sudah jalan langsung selesai
    }
    rr_trace_on = ok;
    irq_restore(flags);

    // Shell menunggu ketiga task TERMINATED (thread_join).
    for (int i = 0; i < RR_TASK_COUNT; i++) {
        if (tids[i] > 0) thread_join(tids[i], NULL, 0);
    }

    flags = irq_save_disable();
    rr_trace_on = false;
    uint32_t count = rr_trace_count;
    irq_restore(flags);

    if (!ok) {
        term_set_color(12, 0);
        kprint("[RR ERROR] Gagal membuat ketiga task (slot thread penuh).\n");
        term_set_color(15, 0);
        return;
    }

    uint32_t total_turns = 0, preempts = 0;
    uint8_t done_order[RR_TASK_COUNT];
    int done_n = 0;
    rr_report_countdown(count, burst, &total_turns, &preempts, done_order, &done_n);
    rr_print_conclusion(total_turns, preempts, done_order, done_n);
}

void cmd_rr(const char* a, const char* b, const char* c) {
    uint32_t burst[RR_TASK_COUNT] = { rr_defaults[0], rr_defaults[1], rr_defaults[2] };

    if (a && strcmp(a, "help") == 0) {
        rr_print_intro(rr_defaults);
        kprint("Penggunaan: rr | rr <A> <B> <C> (tiap jatah 1-60 tick, contoh: rr 9 6 12)\n");
        return;
    }
    if (a) {
        if (!rr_parse_burst(a, &burst[0]) || !rr_parse_burst(b, &burst[1]) ||
            !rr_parse_burst(c, &burst[2])) {
            kprint("Penggunaan: rr | rr <A> <B> <C> (tiap jatah 1-60 tick) | rr help\n");
            return;
        }
    }
    if (thread_available_slots() < RR_TASK_COUNT) {
        kprint("[RR ERROR] Slot thread kurang (butuh 3). Jalankan 'fix_dl' bila ada deadlock.\n");
        return;
    }
    rr_run(burst);
}

// ==========================================
// DEMO THREAD: SIKLUS HIDUP NEW -> READY -> RUNNING -> WAITING -> TERMINATED
// ==========================================
static Mutex mutex_demo;
static volatile uint32_t demo_hasil_hitung = 0;
static volatile uint32_t demo_hasil_tunggu = 0;

// Thread 1: memegang mutex_demo, menjumlah 1..50000, lalu menahan CPU 6 tick
// (cukup panjang untuk kena preempt PIT).
static void demo_hitung(void) {
    TCB* me = &threads[current_slot];
    mutex_lock(&mutex_demo);
    uint32_t sum = 0;
    for (uint32_t i = 1; i <= 50000; i++) sum += i;
    while (me->cpu_ticks < 6) asm volatile("nop");
    demo_hasil_hitung = sum;
    mutex_unlock(&mutex_demo);
}

// Thread 2: tidur 5 tick (WAITING timer), lalu butuh mutex_demo yang masih dipegang
// thread 1 (WAITING mutex), baru menghitung 10!.
static void demo_tunggu(void) {
    thread_sleep_ticks(5);
    mutex_lock(&mutex_demo);
    uint32_t f = 1;
    for (uint32_t i = 2; i <= 10; i++) f *= i;
    demo_hasil_tunggu = f;
    mutex_unlock(&mutex_demo);
}

static void print_lifecycle(int tid) {
    ThreadState st[THREAD_STATE_HISTORY];
    uint32_t tk[THREAD_STATE_HISTORY];
    const char* nt[THREAD_STATE_HISTORY];
    char name[24];
    int count = 0;
    bool found = false;

    uint32_t flags = irq_save_disable();
    int slot = find_thread_slot(tid);
    if (slot >= 0) {
        copy_thread_text(name, sizeof(name), threads[slot].name);
        count = state_history_count[slot];
        for (int i = 0; i < count; i++) {
            st[i] = state_history[slot][i];
            tk[i] = state_history_tick[slot][i];
            nt[i] = state_history_note[slot][i];
        }
        found = true;
    } else {
        for (uint32_t k = 0; k < completed_history_count && !found; k++) {
            ThreadHistoryRecord* r = &completed_history[k];
            if (r->tid != tid) continue;
            copy_thread_text(name, sizeof(name), r->name);
            count = r->state_count;
            for (int i = 0; i < count; i++) { st[i] = r->states[i]; tk[i] = r->ticks[i]; nt[i] = r->notes[i]; }
            found = true;
        }
    }
    irq_restore(flags);
    if (!found || count == 0) { kprint("[DEMO] Riwayat TID tidak ditemukan.\n"); return; }

    static const int LW[3] = { 7, 10, 34 };
    term_set_color(11, 0);
    kprint("--- "); kprint(name); kprint(" (TID "); kprint_int(tid); kprint(") ---\n");
    term_set_color(15, 0);
    tbl_border(LW, 3);
    tbl_cell("WAKTU", LW[0], true); tbl_cell("STATUS", LW[1], false);
    tbl_cell("KETERANGAN", LW[2], false); tbl_end();
    tbl_border(LW, 3);
    for (int i = 0; i < count; i++) {
        char wt[14];
        char num[12];
        wt[0] = 't'; wt[1] = '+';
        uint_to_str(tk[i] - tk[0], num);
        int wn = 2; for (char* q = num; *q; q++) wt[wn++] = *q;
        wt[wn] = '\0';
        char note[40];
        const char* src;
        if (st[i] == THREAD_WAITING) {
            int on = 0;
            const char* pre = "menunggu ";
            for (const char* q = pre; *q; q++) note[on++] = *q;
            for (const char* q = nt[i] ? nt[i] : "event"; *q && on < 38; q++) note[on++] = *q;
            note[on] = '\0';
            src = note;
        } else if (st[i] == THREAD_TERMINATED) {
            src = "tugas selesai, slot dibebaskan";
        } else {
            src = nt[i] ? nt[i] : "-";
        }
        tbl_cell(wt, LW[0], true);
        tbl_cell(state_to_str(st[i]), LW[1], false);
        tbl_cell(src, LW[2], false);
        tbl_end();
    }
    tbl_border(LW, 3);
}

void cmd_demo_thread(void) {
    if (thread_available_slots() < 2) {
        kprint("[DEMO] Slot thread tidak cukup (butuh 2). Coba lagi nanti.\n");
        return;
    }
    mutex_init(&mutex_demo, "mutex_demo");
    demo_hasil_hitung = 0;
    demo_hasil_tunggu = 0;

    kprint("[DEMO THREAD] Membuat 2 thread dengan tugas berbeda:\n");
    int t1 = thread_create_internal("Demo_Hitung", "DEMO", demo_hitung, NULL, NULL, 0);
    int t2 = thread_create_internal("Demo_Tunggu", "DEMO", demo_tunggu, NULL, NULL, 0);
    if (t1 < 0 || t2 < 0) {
        kprint("[THREAD ERROR] Gagal membuat thread demo.\n");
        if (t1 > 0) thread_join(t1, NULL, 0);
        if (t2 > 0) thread_join(t2, NULL, 0);
        return;
    }
    kprint("  TID "); kprint_int(t1); kprint(" Demo_Hitung : jumlah 1..50000, memegang mutex_demo\n");
    kprint("  TID "); kprint_int(t2); kprint(" Demo_Tunggu : tidur 5 tick, lalu minta mutex_demo, hitung 10!\n");
    kprint("Shell menunggu keduanya selesai (thread_join)...\n");

    thread_join(t1, NULL, 0);
    thread_join(t2, NULL, 0);

    kprint("Hasil: Demo_Hitung = "); kprint_uint(demo_hasil_hitung);
    kprint(" | Demo_Tunggu = "); kprint_uint(demo_hasil_tunggu); kprint("\n");
    kprint("=== ALUR STATUS (t+ = tick sejak thread dibuat) ===\n");
    print_lifecycle(t1);
    print_lifecycle(t2);
    term_set_color(10, 0);
    kprint("[OK] Kedua thread TERMINATED. Ketik 'threads' untuk melihatnya di histori.\n");
    term_set_color(15, 0);
}

// ==========================================
// DEMO RACE CONDITION (Syarat 4)
// Dua kasir menaikkan counter bersama masing-masing 100 kali. Harapan = 200.
// Tiap kenaikan = LOAD -> (proses sebentar) -> STORE. Bila PIT mempreempt thread
// di antara LOAD dan STORE, thread lain mengubah counter, lalu STORE yang basi
// menimpanya -> update hilang (lost update).
// ==========================================
#define RACE_TARGET 100
static volatile int race_counter = 0;
static volatile int race_progress[2];
static volatile int race_finished[2];
static bool race_use_mutex = false;
static Mutex mutex_counter;

static void race_worker_body(int id) {
    for (int i = 0; i < RACE_TARGET; i++) {
        if (race_use_mutex) mutex_lock(&mutex_counter);

        int temp = race_counter;                       // 1. LOAD
        uint32_t t0 = rdtsc32();
        uint32_t window = tsc_per_tick / 4;            // 2. "proses" ~1/4 tick
        while ((uint32_t)(rdtsc32() - t0) < window) { }
        race_counter = temp + 1;                       // 3. STORE (bisa basi!)

        if (race_use_mutex) mutex_unlock(&mutex_counter);
        race_progress[id]++;
    }
    race_finished[id] = 1;
}

static void race_worker_1(void) { race_worker_body(0); }
static void race_worker_2(void) { race_worker_body(1); }

static int race_run(bool use_mutex) {
    if (thread_available_slots() < 2) {
        kprint("[THREAD ERROR] Slot kernel tidak cukup untuk demo race.\n");
        return -1;
    }
    mutex_init(&mutex_counter, "mutex_counter");
    race_counter = 0;
    race_progress[0] = race_progress[1] = 0;
    race_finished[0] = race_finished[1] = 0;
    race_use_mutex = use_mutex;

    term_set_color(14, 0);
    kprint(use_mutex ? "\n[RACE - DENGAN MUTEX]\n" : "\n[RACE - TANPA MUTEX]\n");
    term_set_color(15, 0);
    kprint("Counter awal 0. Kasir_1 & Kasir_2 masing-masing +1 sebanyak 100x (harapan 200)\n");

    int t1 = thread_create_internal("Kasir_1_Race", "RACE", race_worker_1, NULL, NULL, 0);
    int t2 = thread_create_internal("Kasir_2_Race", "RACE", race_worker_2, NULL, NULL, 0);
    if (t1 < 0 || t2 < 0) {
        kprint("[THREAD ERROR] Gagal membuat thread race.\n");
        race_finished[0] = race_finished[1] = 1;
        if (t1 > 0) thread_join(t1, NULL, 0);
        if (t2 > 0) thread_join(t2, NULL, 0);
        return -1;
    }

    uint32_t start = system_ticks;
    int check = 0;
    static const int RW[5] = { 3, 7, 7, 15, 15 };
    tbl_border(RW, 5);
    tbl_cell("CEK", RW[0], true); tbl_cell("WAKTU", RW[1], true);
    tbl_cell("COUNTER", RW[2], true); tbl_cell("KASIR_1", RW[3], false);
    tbl_cell("KASIR_2", RW[4], false); tbl_end();
    tbl_border(RW, 5);
    while (!(race_finished[0] && race_finished[1])) {
        thread_sleep_ticks(25);
        check++;
        int s1 = find_thread_slot(t1), s2 = find_thread_slot(t2);
        char w[16], p1[24], p2[24];
        char num[12];
        // WAKTU = "t+<tick>"
        w[0] = 't'; w[1] = '+';
        uint_to_str(system_ticks - start, num);
        int wn = 2; for (char* q = num; *q; q++) w[wn++] = *q;
        w[wn] = '\0';
        // KASIR = "<selesai>/100 <STATUS>"
        for (int who = 0; who < 2; who++) {
            char* out = who == 0 ? p1 : p2;
            int slot_i = who == 0 ? s1 : s2;
            int on = 0;
            uint_to_str((uint32_t)race_progress[who], num);
            for (char* q = num; *q; q++) out[on++] = *q;
            out[on++] = '/'; out[on++] = '1'; out[on++] = '0'; out[on++] = '0'; out[on++] = ' ';
            const char* st = race_finished[who] ? "SELESAI"
                           : (slot_i >= 0 ? state_to_str(threads[slot_i].state) : "-");
            for (const char* q = st; *q; q++) out[on++] = *q;
            out[on] = '\0';
>>>>>>> Stashed changes
        }
        tbl_cell_int(check, RW[0]);
        tbl_cell(w, RW[1], true);
        tbl_cell_int(race_counter, RW[2]);
        tbl_cell(p1, RW[3], false);
        tbl_cell(p2, RW[4], false);
        tbl_end();
    }
<<<<<<< Updated upstream
    kprint("Quantum maksimum setiap giliran 3 tick (30 ms); task selesai saat sisa CPU 0.\n");
    kprint("[DEMO] Selesai.\n");
=======
    tbl_border(RW, 5);
    thread_join(t1, NULL, 0);
    thread_join(t2, NULL, 0);

    int result = race_counter;
    kprint("Kedua kasir selesai. Counter akhir = "); kprint_int(result);
    kprint(" (harapan 200)\n");
    if (result == 200) {
        term_set_color(10, 0);
        kprint(" -> [KONSISTEN] Tidak ada update yang hilang. Mutex berhasil.\n");
    } else {
        term_set_color(12, 0);
        kprint(" -> [RACE CONDITION] "); kprint_int(200 - result);
        kprint(" update hilang!\n");
        term_set_color(15, 0);
        kprint("Menunggu 100 tick lalu cek ulang untuk memastikan...\n");
        thread_sleep_ticks(100);
        kprint("Cek ulang: counter = "); kprint_int(race_counter);
        kprint(" -> tetap sama: bukan belum selesai, tapi data rusak.\n");
    }
    term_set_color(15, 0);
    return result;
}

void cmd_race(const char* mode) {
    bool run_off = true, run_on = true;
    if (mode && mode[0]) {
        if (strcmp(mode, "off") == 0) run_on = false;
        else if (strcmp(mode, "on") == 0) run_off = false;
        else if (strcmp(mode, "both") != 0) {
            kprint("Penggunaan: race [off|on]   (tanpa argumen = jalankan off lalu on)\n");
            return;
        }
    }
    int r_off = -1, r_on = -1;
    if (run_off) r_off = race_run(false);
    if (run_on)  r_on  = race_run(true);
    if (run_off && run_on && r_off >= 0 && r_on >= 0) {
        static const int SW[4] = { 14, 10, 8, 16 };
        kprint("\n=== RINGKASAN RACE CONDITION ===\n");
        tbl_border(SW, 4);
        tbl_cell("MODE", SW[0], false); tbl_cell("COUNTER", SW[1], true);
        tbl_cell("HARAPAN", SW[2], true); tbl_cell("STATUS", SW[3], false); tbl_end();
        tbl_border(SW, 4);
        term_set_color(12, 0);
        tbl_cell("Tanpa mutex", SW[0], false); tbl_cell_int(r_off, SW[1]);
        tbl_cell_int(200, SW[2]);
        tbl_cell(r_off == 200 ? "kebetulan konsisten" : "DATA RUSAK", SW[3], false); tbl_end();
        term_set_color(10, 0);
        tbl_cell("Dengan mutex", SW[0], false); tbl_cell_int(r_on, SW[1]);
        tbl_cell_int(200, SW[2]);
        tbl_cell(r_on == 200 ? "KONSISTEN" : "MASIH SALAH", SW[3], false); tbl_end();
        term_set_color(15, 0);
        tbl_border(SW, 4);
    }
>>>>>>> Stashed changes
}

// ==========================================
// PENGUJIAN DEADLOCK & SOLUSI (Syarat 5)
// ==========================================
static Mutex mutex_edc;
static Mutex mutex_printer;
static int fix_done = 0;
static int deadlock_tids[2] = { -1, -1 };
static const char* deadlock_thread_names[2] = { "Kasir1_DL", "Kasir2_DL" };

static bool deadlock_thread_active(int index) {
    int tid = deadlock_tids[index];
    return tid > 0 && tid < MAX_THREADS && threads[tid].active &&
        strcmp(threads[tid].name, deadlock_thread_names[index]) == 0;
}

static void kasir1_deadlock(void) {
    mutex_lock(&mutex_edc);
    kprint("  [Kasir 1] Mengunci Mesin EDC, mencoba mengambil Printer Struk...\n");
    thread_sleep_ticks(5);
    mutex_lock(&mutex_printer);
    kprint("  [Kasir 1] Selesai transaksi.\n");
    mutex_unlock(&mutex_printer);
    mutex_unlock(&mutex_edc);
}

static void kasir2_deadlock(void) {
    mutex_lock(&mutex_printer);
    kprint("  [Kasir 2] Mengunci Printer Struk, mencoba mengambil Mesin EDC...\n");
    thread_sleep_ticks(5);
    mutex_lock(&mutex_edc);
    kprint("  [Kasir 2] Selesai transaksi.\n");
    mutex_unlock(&mutex_edc);
    mutex_unlock(&mutex_printer);
}

void cmd_test_deadlock(void) {
    if (deadlock_thread_active(0) || deadlock_thread_active(1)) {
        kprint("[INFO] Simulasi deadlock masih aktif. Jalankan 'fix_dl' sebelum mengulang.\n");
        return;
    }

    mutex_init(&mutex_edc, "mutex_edc");
    mutex_init(&mutex_printer, "mutex_printer");

    kprint("[SIMULASI DEADLOCK] Menjalankan Kasir 1 & Kasir 2 dengan urutan kunci berlawanan...\n");
    deadlock_tids[0] = thread_create("Kasir1_DL", kasir1_deadlock);
    deadlock_tids[1] = thread_create("Kasir2_DL", kasir2_deadlock);

    thread_sleep_ticks(15);
    term_set_color(14, 0);
    kprint("[INFO] Kedua kasir saling menunggu (DEADLOCK)! Cek 'threads': status WAITING.\n");
    kprint("  - mutex_edc owner TID: "); kprint_int(mutex_edc.owner_tid);
    kprint(" | mutex_printer owner TID: "); kprint_int(mutex_printer.owner_tid); kprint("\n");
    term_set_color(15, 0);
}

static void kasir_ordered_lock(void) {
    mutex_lock(&mutex_edc);
    mutex_lock(&mutex_printer);
    kprint("  [Kasir] Berhasil mengunci EDC -> Printer -> Transaksi selesai!\n");
    mutex_unlock(&mutex_printer);
    mutex_unlock(&mutex_edc);
    fix_done++;
}

void cmd_fix_deadlock(void) {
    int terminated = 0;

    asm volatile("cli");
    for (int i = 0; i < 2; i++) {
        int tid = deadlock_tids[i];
        if (deadlock_thread_active(i)) {
            threads[tid].active = false;
            set_thread_state(tid, THREAD_TERMINATED);
            threads[tid].wait_reason = "-";
            terminated++;
        }
        deadlock_tids[i] = -1;
    }

    mutex_init(&mutex_edc, "mutex_edc");
    mutex_init(&mutex_printer, "mutex_printer");
    asm volatile("sti");

    if (terminated == 0) {
        kprint("[INFO] Tidak ada thread kasir deadlock yang aktif untuk dihentikan.\n");
        return;
    }

    // Terapkan urutan penguncian yang konsisten untuk mencegah circular wait.
    kasir_ordered_lock();

    term_set_color(10, 0);
    kprint("[SUKSES] Thread Kasir_DL dihentikan dan mutex direset. Ketik 'threads' untuk cek status TERMINATED.\n");
    kprint("[SOLUSI] Urutan kunci EDC -> Printer berhasil diterapkan. Total demo solusi: ");
    kprint_int(fix_done);
    kprint("\n");
    term_set_color(15, 0);
<<<<<<< Updated upstream
}

// ==========================================
// EKSTENSI DINAMIS THREAD & ROUND-ROBIN (4 SLOT + KFREE)
// ==========================================
#define MAX_DYN_THREADS 4
#define MAX_DYN_RR_LOGS 12

static DynThreadRecord* dyn_thread_head = NULL;
static DynRRTurnLog* dyn_rr_log_head = NULL;
static int dyn_next_tid = 1;
static volatile uint32_t dyn_active_burst = 0;
static volatile int dyn_current_tid = -1;
static char dyn_current_name[32];
static char dyn_current_detail[48];
static volatile bool dyn_trace_active = false;
static bool dyn_boot_phase = true;

static void dyn_prune_rr_logs(size_t max_keep) {
    size_t count = 0;
    DynRRTurnLog* p = dyn_rr_log_head;
    while (p) {
        count++;
        p = p->next;
    }
    while (count > max_keep && dyn_rr_log_head) {
        DynRRTurnLog* old = dyn_rr_log_head;
        dyn_rr_log_head = old->next;
        kfree(old);
        count--;
    }
}

static void dyn_prune_to_limit(size_t max_keep) {
    size_t count = 0;
    DynThreadRecord* p = dyn_thread_head;
    while (p) {
        count++;
        p = p->next;
    }
    while (count > max_keep && dyn_thread_head) {
        DynThreadRecord* prev = NULL;
        DynThreadRecord* curr = dyn_thread_head;
        while (curr->next) {
            prev = curr;
            curr = curr->next;
        }
        if (prev) prev->next = NULL;
        else dyn_thread_head = NULL;
        kfree(curr);
        count--;
    }
}

static void dyn_append_rr_log(int tid, const char* name, const char* detail,
                              uint32_t q_used, uint32_t rem_ticks, const char* st_str) {
    DynRRTurnLog* node = (DynRRTurnLog*)kmalloc(sizeof(DynRRTurnLog));
    if (!node) return;
    node->tid = tid;
    strcpy(node->name, name);
    strcpy(node->op_detail, detail);
    node->quantum_used = q_used;
    node->remaining_ticks = rem_ticks;
    node->status_str = st_str;
    node->next = NULL;

    if (!dyn_rr_log_head) {
        dyn_rr_log_head = node;
    } else {
        DynRRTurnLog* p = dyn_rr_log_head;
        while (p->next) p = p->next;
        p->next = node;
    }
    dyn_prune_rr_logs(MAX_DYN_RR_LOGS);
}

void rr_dynamic_record_turn(int tid, const char* name, const char* op_detail,
                            uint32_t quantum_used, uint32_t remaining_ticks, const char* status_str) {
    dyn_append_rr_log(tid, name, op_detail, quantum_used, remaining_ticks, status_str);
}

static void dyn_upsert_thread_record(int tid, const char* name, const char* detail,
                                     ThreadState state, uint32_t q_used, uint32_t t_ticks,
                                     uint32_t burst, bool active) {
    DynThreadRecord* curr = dyn_thread_head;
    while (curr) {
        if (curr->tid == tid) {
            curr->state = state;
            curr->quantum_used = q_used;
            curr->total_ticks = t_ticks;
            if (burst > 0) curr->burst_ticks = burst;
            curr->active = active;
            if (detail && detail[0]) strcpy(curr->op_detail, detail);
            return;
        }
        curr = curr->next;
    }

    DynThreadRecord* rec = (DynThreadRecord*)kmalloc(sizeof(DynThreadRecord));
    if (!rec) return;
    rec->tid = tid;
    strcpy(rec->name, name);
    strcpy(rec->op_detail, detail ? detail : "-");
    rec->state = state;
    rec->quantum_used = q_used;
    rec->total_ticks = t_ticks;
    rec->burst_ticks = (burst == 0) ? 1 : burst;
    rec->active = active;

    // Masukkan di depan agar aktivitas baru menempati slot teratas & mendorong yang lama
    rec->next = dyn_thread_head;
    dyn_thread_head = rec;

    dyn_prune_to_limit(MAX_DYN_THREADS);
}

static void dyn_run_rr_slices(int tid, const char* name, const char* detail, uint32_t burst) {
    uint32_t remaining = (burst == 0) ? 1 : burst;
    uint32_t used_so_far = 0;

    dyn_upsert_thread_record(tid, name, detail, THREAD_NEW, 0, 0, remaining, true);
    dyn_upsert_thread_record(tid, name, detail, THREAD_READY, 0, 0, remaining, true);

    while (remaining > 0) {
        uint32_t slice = (remaining > RR_QUANTUM_TICKS) ? RR_QUANTUM_TICKS : remaining;
        used_so_far += slice;
        remaining -= slice;
        dyn_upsert_thread_record(tid, name, detail, THREAD_RUNNING, slice, used_so_far, burst, true);
        const char* st = (remaining == 0) ? "TERMINATED" : "READY";
        dyn_append_rr_log(tid, name, detail, slice, remaining, st);
    }

    dyn_upsert_thread_record(tid, name, detail, THREAD_TERMINATED, 0, used_so_far, burst, false);
    dyn_prune_to_limit(MAX_DYN_THREADS);
}

int thread_create_dynamic(const char* name, const char* op_detail, uint32_t burst_ticks, void (*entry)(void)) {
    (void)entry;
    int tid = dyn_next_tid++;
    dyn_current_tid = tid;
    strcpy(dyn_current_name, name ? name : "CRUD_Thread");
    strcpy(dyn_current_detail, op_detail ? op_detail : "-");
    dyn_active_burst = (burst_ticks == 0) ? 1 : burst_ticks;

    dyn_run_rr_slices(tid, dyn_current_name, dyn_current_detail, dyn_active_burst);
    return tid;
}

void thread_trace_crud_op(const char* module_tag, const char* op_name, const char* target_name, uint32_t burst_ticks) {
    if (dyn_trace_active) return;
    dyn_trace_active = true;

    uint32_t eflags;
    asm volatile("pushfl; popl %0" : "=r"(eflags));
    if ((eflags & 0x200) != 0) {
        dyn_boot_phase = false;
    }

    char tname[32];
    char detail[48];
    tname[0] = '\0';
    detail[0] = '\0';

    size_t pos = 0;
    const char* src1 = module_tag ? module_tag : "CRUD";
    for (size_t i = 0; src1[i] && pos + 1 < sizeof(tname); i++) tname[pos++] = src1[i];
    if (pos + 1 < sizeof(tname)) tname[pos++] = '_';
    const char* src2 = op_name ? op_name : "OP";
    for (size_t i = 0; src2[i] && pos + 1 < sizeof(tname); i++) tname[pos++] = src2[i];
    tname[pos] = '\0';

    size_t dpos = 0;
    const char* s_op = op_name ? op_name : "op";
    for (size_t i = 0; s_op[i] && dpos + 1 < sizeof(detail); i++) detail[dpos++] = s_op[i];
    if (dpos + 1 < sizeof(detail)) detail[dpos++] = ':';
    const char* s_tg = target_name ? target_name : "-";
    for (size_t i = 0; s_tg[i] && dpos + 1 < sizeof(detail); i++) detail[dpos++] = s_tg[i];
    detail[dpos] = '\0';

    if (!dyn_boot_phase) {
        thread_create_dynamic(tname, detail, burst_ticks, NULL);
    }
    dyn_trace_active = false;
}

void cmd_threads_dynamic(void) {
    kprint("\n=== DAFTAR THREAD DINAMIS (MAKS. 4 SLOT, QUANTUM TETAP 3 TICK) ===\n");
    kprint("SLOT | TID | NAMA THREAD          | STATUS     | DETAIL OPERASI\n");
    kprint("-----+-----+----------------------+------------+----------------------\n");
    DynThreadRecord* curr = dyn_thread_head;
    if (!curr) {
        kprint(" (Belum ada thread dinamis tercatat; jalankan operasi CRUD)\n");
        return;
    }
    int slot = 1;
    while (curr && slot <= MAX_DYN_THREADS) {
        kprint("  "); kprint_int(slot++); kprint("  | ");
        kprint_int(curr->tid); kprint("  | ");
        kprint(curr->name);
        int pad = 20 - (int)strlen(curr->name);
        while (pad-- > 0) kprint(" ");
        kprint(" | ");
        kprint(state_to_str(curr->state));
        pad = 10 - (int)strlen(state_to_str(curr->state));
        while (pad-- > 0) kprint(" ");
        kprint(" | ");
        kprint(curr->op_detail);
        kprint("\n");
        curr = curr->next;
    }
}

void cmd_demo_rr_dynamic(void) {
    kprint("=== HISTORI ROUND-ROBIN DINAMIS (QUANTUM TETAP = ");
    kprint_int(RR_QUANTUM_TICKS);
    kprint(" TICK) ===\n");

    DynRRTurnLog* log = dyn_rr_log_head;
    if (!log) {
        kprint(" (Belum ada histori giliran dinamis; jalankan operasi CRUD/race/deadlock)\n");
        return;
    }
    int idx = 1;
    while (log) {
        kprint("Giliran "); kprint_int(idx++);
        kprint(" [TID "); kprint_int(log->tid); kprint(" - "); kprint(log->name);
        kprint(" ("); kprint(log->op_detail); kprint(")]: pakai ");
        kprint_int((int)log->quantum_used);
        kprint(" tick; sisa "); kprint_int((int)log->remaining_ticks);
        kprint(" tick; status "); kprint(log->status_str); kprint("\n");
        log = log->next;
    }
    kprint("Quantum maksimum 3 tick (30 ms); riwayat otomatis di-kfree agar heap hemat.\n");
=======
>>>>>>> Stashed changes
}