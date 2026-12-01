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
#define RR_QUANTUM_TICKS 3
#define THREAD_STATE_HISTORY 160
#define THREAD_COMPLETED_HISTORY 16
#define RR_TURN_HISTORY 512
static TCB threads[THREAD_MAX_THREADS];
static volatile ThreadState state_history[THREAD_MAX_THREADS][THREAD_STATE_HISTORY];
static volatile uint8_t state_history_count[THREAD_MAX_THREADS];
static volatile uint32_t thread_wake_ticks[THREAD_MAX_THREADS];
static const char timer_wait_reason[] = "timer";
static volatile int current_slot = 0;
static volatile uint32_t system_ticks = 0;
static uint32_t quantum_ticks = 0;
typedef struct {
    int tid;
    char name[24];
    char job_type[16];
    ThreadState state;
    uint32_t cpu_ticks;
    int result_code;
    bool has_result;
    ThreadState states[THREAD_STATE_HISTORY];
    uint8_t state_count;
} ThreadHistoryRecord;

typedef struct {
    int tid;
    uint32_t slice_ticks;
    uint32_t remaining_ticks;
} RRTurnRecord;

static ThreadHistoryRecord completed_history[THREAD_COMPLETED_HISTORY];
static volatile uint32_t completed_history_next = 0;
static volatile uint32_t completed_history_count = 0;
static volatile RRTurnRecord rr_turn_history[RR_TURN_HISTORY];
static volatile uint32_t rr_turn_count = 0;
static volatile bool rr_turn_overflow = false;
static uint32_t next_tid = 1;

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
    }
    return -1;
}

static void archive_thread_slot(int slot) {
    if (threads[slot].tid <= 0) return;

    uint32_t index = completed_history_next;
    ThreadHistoryRecord* record = &completed_history[index];
    record->tid = threads[slot].tid;
    copy_thread_text(record->name, sizeof(record->name), threads[slot].name);
    copy_thread_text(record->job_type, sizeof(record->job_type), threads[slot].job_type);
    record->state = THREAD_TERMINATED;
    record->cpu_ticks = threads[slot].cpu_ticks;
    record->result_code = threads[slot].result_code;
    record->has_result = threads[slot].has_result;
    record->state_count = state_history_count[slot];
    for (int i = 0; i < record->state_count; i++) {
        record->states[i] = state_history[slot][i];
    }
    completed_history_next = (index + 1) % THREAD_COMPLETED_HISTORY;
    if (completed_history_count < THREAD_COMPLETED_HISTORY) completed_history_count++;
}

static void set_thread_state(int slot, ThreadState state) {
    if (slot < 0 || slot >= THREAD_MAX_THREADS) return;
    if (threads[slot].state == state) return;

    if (state_history_count[slot] >= THREAD_STATE_HISTORY) {
        for (int i = 1; i < THREAD_STATE_HISTORY; i++) {
            state_history[slot][i - 1] = state_history[slot][i];
        }
        state_history_count[slot] = THREAD_STATE_HISTORY - 1;
    }
    state_history[slot][state_history_count[slot]++] = state;
    threads[slot].state = state;
    if (state == THREAD_TERMINATED) archive_thread_slot(slot);
}

static void thread_exit(void) {
    uint32_t flags = irq_save_disable();
    threads[current_slot].active = false;
    set_thread_state(current_slot, THREAD_TERMINATED);
    irq_restore(flags);
    while (1) thread_yield();
}

static void thread_context_worker(void) {
    TCB* thread = &threads[current_slot];
    if (thread->context_entry) {
        thread->result_code = thread->context_entry(thread->context_words);
    }
}

static void rr_cpu_worker(void) {
    thread_sleep_ticks(1);
    while (1) asm volatile("nop");
}

void scheduler_init(void) {
    for (int slot = 0; slot < THREAD_MAX_THREADS; slot++) {
        threads[slot].tid = -1;
        threads[slot].name[0] = '\0';
        threads[slot].job_type[0] = '\0';
        threads[slot].active = false;
        threads[slot].state = THREAD_TERMINATED;
        threads[slot].cpu_ticks = 0;
        threads[slot].cpu_budget = 0;
        threads[slot].context_entry = NULL;
        threads[slot].context_size = 0;
        threads[slot].result_code = 0;
        threads[slot].has_result = false;
        state_history_count[slot] = 0;
        thread_wake_ticks[slot] = 0;
        threads[slot].wait_reason = "-";
    }
    threads[0].tid = 0;
    strcpy(threads[0].name, "Shell_Utama");
    strcpy(threads[0].job_type, "SHELL");
    threads[0].active = true;
    threads[0].wait_reason = "-";
    current_slot = 0;
    next_tid = 1;
    quantum_ticks = 0;
    completed_history_next = 0;
    completed_history_count = 0;
    rr_turn_count = 0;
    rr_turn_overflow = false;
    set_thread_state(0, THREAD_RUNNING);
}

static int thread_create_internal(const char* name, const char* job_type,
                                  void (*entry)(void), ThreadContextEntry context_entry,
                                  const void* context, size_t context_size, uint32_t cpu_budget) {
    if ((!entry && !context_entry) || !name || !job_type ||
        strlen(name) >= sizeof(threads[0].name) ||
        strlen(job_type) >= sizeof(threads[0].job_type) ||
        context_size > THREAD_CONTEXT_SIZE || (context_size > 0 && !context)) {
        return -1;
    }

    uint32_t flags = irq_save_disable();
    int slot = -1;
    for (int i = 1; i < THREAD_MAX_THREADS; i++) {
        if (!threads[i].active && threads[i].state == THREAD_TERMINATED) {
            slot = i;
            break;
        }
    }
    if (slot < 0 || next_tid > 0x7FFFFFFFU) {
        irq_restore(flags);
        return -1;
    }

    threads[slot].tid = (int)next_tid++;
    copy_thread_text(threads[slot].name, sizeof(threads[slot].name), name);
    copy_thread_text(threads[slot].job_type, sizeof(threads[slot].job_type), job_type);
    state_history_count[slot] = 0;
    thread_wake_ticks[slot] = 0;
    threads[slot].cpu_ticks = 0;
    threads[slot].cpu_budget = cpu_budget;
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
    set_thread_state(slot, THREAD_NEW);

    void (*start)(void) = context_entry ? thread_context_worker : entry;
    uint32_t* sp = (uint32_t*)(threads[slot].stack + sizeof(threads[slot].stack));
    *(--sp) = (uint32_t)thread_exit;
    *(--sp) = 0x00000202;
    *(--sp) = 0x08;
    *(--sp) = (uint32_t)start;
    for (int i = 0; i < 8; i++) *(--sp) = 0;
    threads[slot].esp = (uint32_t)sp;
    set_thread_state(slot, THREAD_READY);
    threads[slot].active = true;
    int tid = threads[slot].tid;
    irq_restore(flags);
    return tid;
}

int thread_create(const char* name, void (*entry)(void)) {
    return thread_create_internal(name, "KERNEL", entry, NULL, NULL, 0, 0);
}

int thread_create_with_context(const char* name, const char* job_type,
                               ThreadContextEntry entry, const void* context, size_t context_size) {
    if (!entry) return -1;
    return thread_create_internal(name, job_type, NULL, entry, context, context_size, 0);
}

int thread_create_cpu_task(const char* name, uint32_t cpu_budget) {
    if (cpu_budget == 0 || cpu_budget > RR_MAX_BURST_TICKS) return -1;
    return thread_create_internal(name, "ROUND_ROBIN", rr_cpu_worker, NULL, NULL, 0, cpu_budget);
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
    }

    for (;;) {
        uint32_t flags = irq_save_disable();
        int slot = find_thread_slot(tid);
        if (slot < 0) {
            irq_restore(flags);
            return false;
        }
        if (!threads[slot].active && threads[slot].state == THREAD_TERMINATED) {
            bool valid_size = !context_out || context_size == threads[slot].context_size;
            if (valid_size && context_out) {
                for (size_t i = 0; i < context_size; i++) {
                    ((uint8_t*)context_out)[i] = ((const uint8_t*)threads[slot].context_words)[i];
                }
            }
            irq_restore(flags);
            return valid_size;
        }
        irq_restore(flags);
        thread_yield();
    }
}

static uint32_t schedule_next(uint32_t old_esp) {
    threads[current_slot].esp = old_esp;
    if (threads[current_slot].state == THREAD_RUNNING) {
        set_thread_state(current_slot, THREAD_READY);
    }

    int next = current_slot;
    for (int offset = 1; offset <= THREAD_MAX_THREADS; offset++) {
        int slot = (current_slot + offset) % THREAD_MAX_THREADS;
        if (threads[slot].active && threads[slot].state == THREAD_READY) {
            next = slot;
            break;
        }
    }

    current_slot = next;
    set_thread_state(current_slot, THREAD_RUNNING);
    quantum_ticks = 0;
    return threads[current_slot].esp;
}

static void wake_sleeping_threads(void) {
    for (int slot = 1; slot < THREAD_MAX_THREADS; slot++) {
        if (threads[slot].active && threads[slot].state == THREAD_WAITING &&
            threads[slot].wait_reason == timer_wait_reason &&
            (int32_t)(system_ticks - thread_wake_ticks[slot]) >= 0) {
            set_thread_state(slot, THREAD_READY);
            threads[slot].wait_reason = "-";
        }
    }
}

static void rr_record_turn(int slot) {
    if (rr_turn_count >= RR_TURN_HISTORY) {
        rr_turn_overflow = true;
        return;
    }
    volatile RRTurnRecord* record = &rr_turn_history[rr_turn_count++];
    record->tid = threads[slot].tid;
    record->slice_ticks = quantum_ticks;
    record->remaining_ticks = threads[slot].cpu_budget - threads[slot].cpu_ticks;
}

uint32_t timer_handler_c(uint32_t old_esp) {
    system_ticks++;
    outb(0x20, 0x20);
    wake_sleeping_threads();

    if (!threads[current_slot].active || threads[current_slot].state != THREAD_RUNNING) {
        return schedule_next(old_esp);
    }

    threads[current_slot].cpu_ticks++;
    quantum_ticks++;
    if (threads[current_slot].cpu_budget > 0 &&
        threads[current_slot].cpu_ticks >= threads[current_slot].cpu_budget) {
        rr_record_turn(current_slot);
        threads[current_slot].active = false;
        set_thread_state(current_slot, THREAD_TERMINATED);
        return schedule_next(old_esp);
    }
    if (quantum_ticks < RR_QUANTUM_TICKS) {
        threads[current_slot].esp = old_esp;
        return old_esp;
    }

    if (threads[current_slot].cpu_budget > 0) rr_record_turn(current_slot);
    return schedule_next(old_esp);
}

uint32_t yield_handler_c(uint32_t old_esp) {
    return schedule_next(old_esp);
}

void thread_yield(void) {
    asm volatile("int $0x80");
}

void thread_sleep_ticks(int ticks) {
    uint32_t flags;
    asm volatile("pushfl; popl %0" : "=r"(flags));
    if ((flags & 0x200) == 0 || ticks <= 0) return;

    if (current_slot == 0) {
        uint32_t target = system_ticks + (uint32_t)ticks;
        while ((int32_t)(system_ticks - target) < 0) thread_yield();
        return;
    }

    flags = irq_save_disable();
    thread_wake_ticks[current_slot] = system_ticks + (uint32_t)ticks;
    threads[current_slot].wait_reason = timer_wait_reason;
    set_thread_state(current_slot, THREAD_WAITING);
    irq_restore(flags);
    thread_yield();
}

static const char* state_to_str(ThreadState state) {
    switch (state) {
        case THREAD_NEW: return "NEW";
        case THREAD_READY: return "READY";
        case THREAD_RUNNING: return "RUNNING";
        case THREAD_WAITING: return "WAITING";
        case THREAD_TERMINATED: return "TERMINATED";
        default: return "UNKNOWN";
    }
}

static void print_thread_row(int tid, const char* name, const char* job_type,
                             ThreadState state, uint32_t cpu_ticks, bool has_result,
                             int result_code, const volatile ThreadState* states,
                             uint8_t state_count) {
    kprint(" "); kprint_int(tid); kprint(" | ");
    kprint(name);
    int pad = 18 - (int)strlen(name);
    while (pad-- > 0) kprint(" ");
    kprint(" | "); kprint(state_to_str(state));
    pad = 10 - (int)strlen(state_to_str(state));
    while (pad-- > 0) kprint(" ");
    kprint(" | "); kprint(job_type);
    pad = 14 - (int)strlen(job_type);
    while (pad-- > 0) kprint(" ");
    kprint(" | "); kprint_int((int)cpu_ticks);
    kprint(" | ");
    if (!has_result) kprint("-");
    else kprint(result_code ? "OK" : "FAIL");
    kprint("\n   Siklus: ");
    if (state_count == 0) kprint(state_to_str(state));
    else {
        for (int i = 0; i < state_count; i++) {
            if (i) kprint(" -> ");
            kprint(state_to_str(states[i]));
        }
    }
    kprint("\n");
}

void cmd_threads(void) {
    kprint("=== KERNEL THREADS (slot aktif + histori selesai) ===\n");
    kprint("TID | NAMA THREAD        | STATUS     | JENIS          | CPU TICK | HASIL\n");
    kprint("----+--------------------+------------+----------------+----------+------\n");
    for (int slot = 0; slot < THREAD_MAX_THREADS; slot++) {
        if (threads[slot].name[0] && (threads[slot].active || threads[slot].state != THREAD_TERMINATED)) {
            uint8_t history_start = 0;
            uint8_t history_count = state_history_count[slot];
            if (slot == 0 && history_count > 8) {
                history_start = history_count - 8;
                history_count = 8;
            }
            print_thread_row(threads[slot].tid, threads[slot].name, threads[slot].job_type,
                             threads[slot].state, threads[slot].cpu_ticks,
                             threads[slot].has_result, threads[slot].result_code,
                             &state_history[slot][history_start], history_count);
        }
    }
    for (uint32_t offset = 0; offset < completed_history_count; offset++) {
        uint32_t index = (completed_history_next + THREAD_COMPLETED_HISTORY - 1 - offset) %
                         THREAD_COMPLETED_HISTORY;
        ThreadHistoryRecord* record = &completed_history[index];
        print_thread_row(record->tid, record->name, record->job_type, record->state,
                         record->cpu_ticks, record->has_result, record->result_code,
                         record->states, record->state_count);
    }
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
        uint32_t flags = irq_save_disable();
        if (m->locked == 0) {
            m->locked = 1;
            m->owner_tid = threads[current_slot].tid;
            if (threads[current_slot].state == THREAD_WAITING) {
                set_thread_state(current_slot, THREAD_RUNNING);
            }
            threads[current_slot].wait_reason = "-";
            irq_restore(flags);
            return;
        }
        set_thread_state(current_slot, THREAD_WAITING);
        threads[current_slot].wait_reason = m->name;
        irq_restore(flags);
        thread_yield();
    }
}

void mutex_unlock(Mutex* m) {
    uint32_t flags = irq_save_disable();
    bool released = false;
    if (m->owner_tid == threads[current_slot].tid) {
        m->locked = 0;
        m->owner_tid = -1;
        released = true;
    }
    if (released) {
        for (int i = 0; i < THREAD_MAX_THREADS; i++) {
            if (threads[i].active && threads[i].state == THREAD_WAITING &&
                threads[i].wait_reason == m->name) {
                set_thread_state(i, THREAD_READY);
                threads[i].wait_reason = "-";
            }
        }
    }
    irq_restore(flags);
}

// ==========================================
// PENGUJIAN RACE CONDITION (Syarat 4)
// ==========================================
static volatile int shared_stok_promo = 1000;
static volatile int kasir_selesai = 0;
static bool race_use_mutex = false;
static Mutex mutex_stok;

static void worker_kasir_race(void) {
    for (int i = 0; i < 500; i++) {
        if (race_use_mutex) mutex_lock(&mutex_stok);

        int temp = shared_stok_promo;
        if (i % 5 == 0) thread_yield();
        shared_stok_promo = temp - 1;

        if (race_use_mutex) mutex_unlock(&mutex_stok);
    }
    kasir_selesai++;
}

void cmd_test_race(bool use_mutex) {
    mutex_init(&mutex_stok, "mutex_stok");
    shared_stok_promo = 1000;
    kasir_selesai = 0;
    race_use_mutex = use_mutex;

    if (thread_available_slots() < 2) {
        kprint("[THREAD ERROR] Slot kernel tidak cukup untuk menjalankan tes race.\n");
        return;
    }

    kprint(use_mutex ? "[TEST RACE - DENGAN MUTEX] " : "[TEST RACE - TANPA MUTEX] ");
    kprint("Stok awal = 1000. Kasir 1 & Kasir 2 masing-masing potong 500...\n");

    int first_tid = thread_create("Kasir_1_Race", worker_kasir_race);
    if (first_tid < 0) {
        kprint("[THREAD ERROR] Gagal membuat thread tes race.\n");
        return;
    }
    if (thread_create("Kasir_2_Race", worker_kasir_race) < 0) {
        kprint("[THREAD ERROR] Thread kedua gagal dibuat; menunggu task pertama selesai.\n");
        while (kasir_selesai < 1) thread_yield();
        return;
    }

    while (kasir_selesai < 2) {
        thread_yield();
    }

    kprint("Hasil akhir stok (seharusnya 0): ");
    kprint_int(shared_stok_promo);
    if (shared_stok_promo == 0) {
        term_set_color(10, 0);
        kprint(" -> [KONSISTEN / AMAN!]\n");
    } else {
        term_set_color(12, 0);
        kprint(" -> [DATA RUSAK / RACE CONDITION TERJADI!]\n");
    }
    term_set_color(15, 0);
}

// ==========================================
// DEMO ROUND-ROBIN PREEMPTIVE DENGAN THREAD KERNEL
// ==========================================
void cmd_demo_round_robin(int task_count, const uint32_t* cpu_budgets) {
    if (!cpu_budgets || task_count < 1 || task_count >= THREAD_MAX_THREADS) {
        kprint("[DEMO] Jumlah task tidak valid.\n");
        return;
    }
    for (int i = 0; i < task_count; i++) {
        if (cpu_budgets[i] == 0 || cpu_budgets[i] > RR_MAX_BURST_TICKS) {
            kprint("[DEMO] Setiap beban CPU harus berupa 1-");
            kprint_int(RR_MAX_BURST_TICKS);
            kprint(" tick.\n");
            return;
        }
    }
    if (thread_available_slots() < task_count) {
        kprint("[DEMO] Slot tidak cukup: tersedia ");
        kprint_int(thread_available_slots());
        kprint(", diminta ");
        kprint_int(task_count);
        kprint(". Tunggu thread selesai atau batalkan pekerjaan yang menunggu.\n");
        return;
    }

    uint32_t flags = irq_save_disable();
    rr_turn_count = 0;
    rr_turn_overflow = false;
    irq_restore(flags);

    int tids[THREAD_MAX_THREADS - 1];
    char names[THREAD_MAX_THREADS - 1][24];
    for (int i = 0; i < task_count; i++) {
        for (int j = 0; j < (int)sizeof(names[i]); j++) names[i][j] = '\0';
        names[i][0] = 'R';
        names[i][1] = 'R';
        names[i][2] = '_';
        if (task_count > 9) names[i][3] = (char)('0' + (i + 1) / 10);
        int digit_index = task_count > 9 ? 4 : 3;
        names[i][digit_index] = (char)('0' + (i + 1) % 10);

        tids[i] = thread_create_cpu_task(names[i], cpu_budgets[i]);
        if (tids[i] < 0) {
            uint32_t cancel_flags = irq_save_disable();
            for (int j = 0; j < i; j++) {
                int slot = find_thread_slot(tids[j]);
                if (slot >= 0 && threads[slot].active) {
                    threads[slot].active = false;
                    set_thread_state(slot, THREAD_TERMINATED);
                }
            }
            irq_restore(cancel_flags);
            kprint("[DEMO] Gagal membuat task; task yang sempat dibuat dihentikan.\n");
            return;
        }
    }

    kprint("[DEMO ROUND-ROBIN] "); kprint_int(task_count);
    kprint(" task kernel; quantum PIT 3 tick. Beban CPU (tick): ");
    for (int i = 0; i < task_count; i++) {
        if (i) kprint(", ");
        kprint(names[i]); kprint("="); kprint_int((int)cpu_budgets[i]);
    }
    kprint("\n");

    for (int i = 0; i < task_count; i++) {
        if (!thread_join(tids[i], NULL, 0)) {
            kprint("[DEMO] Gagal menunggu TID ");
            kprint_int(tids[i]);
            kprint(".\n");
            return;
        }
    }

    kprint("=== GILIRAN PIT (CPU tick aktual) ===\n");
    for (uint32_t i = 0; i < rr_turn_count; i++) {
        volatile RRTurnRecord* turn = &rr_turn_history[i];
        int task = 0;
        while (task < task_count && tids[task] != turn->tid) task++;
        if (task == task_count) continue;
        kprint("Giliran "); kprint_int((int)i + 1);
        kprint(": TID "); kprint_int(turn->tid);
        kprint(" "); kprint(names[task]);
        kprint(" memakai "); kprint_int((int)turn->slice_ticks);
        kprint(" tick; sisa "); kprint_int((int)turn->remaining_ticks);
        kprint(" tick; status ");
        kprint(turn->remaining_ticks == 0 ? "TERMINATED\n" : "READY\n");
    }
    if (rr_turn_overflow) {
        kprint("[INFO] Histori giliran mencapai batas tetap ");
        kprint_int(RR_TURN_HISTORY);
        kprint(" baris; total CPU tiap thread tetap tercatat.\n");
    }
    kprint("[DEMO] Semua task selesai dan masuk histori thread.\n");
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
    int slot = find_thread_slot(tid);
    return slot > 0 && threads[slot].active &&
        strcmp(threads[slot].name, deadlock_thread_names[index]) == 0;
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
    if (thread_available_slots() < 2) {
        kprint("[THREAD ERROR] Slot kernel tidak cukup untuk simulasi deadlock.\n");
        return;
    }

    kprint("[SIMULASI DEADLOCK] Menjalankan Kasir 1 & Kasir 2 dengan urutan kunci berlawanan...\n");
    deadlock_tids[0] = thread_create("Kasir1_DL", kasir1_deadlock);
    deadlock_tids[1] = thread_create("Kasir2_DL", kasir2_deadlock);
    if (deadlock_tids[0] < 0 || deadlock_tids[1] < 0) {
        kprint("[THREAD ERROR] Gagal membuat kedua thread deadlock.\n");
        if (deadlock_tids[0] > 0) {
            int slot = find_thread_slot(deadlock_tids[0]);
            while (slot >= 0 && threads[slot].active &&
                   strcmp(threads[slot].name, deadlock_thread_names[0]) == 0 &&
                   threads[slot].state != THREAD_WAITING) {
                thread_yield();
                slot = find_thread_slot(deadlock_tids[0]);
            }
        }
        return;
    }

    thread_sleep_ticks(15);
    term_set_color(14, 0);
    kprint("[INFO] Kedua kasir saling menunggu (DEADLOCK)! Cek 'threads' (WAITING) & 'demo_rr'.\n");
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

    uint32_t flags = irq_save_disable();
    for (int i = 0; i < 2; i++) {
        int tid = deadlock_tids[i];
        int slot = find_thread_slot(tid);
        if (deadlock_thread_active(i)) {
            threads[slot].active = false;
            set_thread_state(slot, THREAD_TERMINATED);
            threads[slot].wait_reason = "-";
            terminated++;
        }
        deadlock_tids[i] = -1;
    }

    mutex_init(&mutex_edc, "mutex_edc");
    mutex_init(&mutex_printer, "mutex_printer");
    irq_restore(flags);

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
}
