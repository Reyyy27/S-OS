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
#define MAX_THREADS 8
#define RR_QUANTUM_TICKS 3
#define RR_DEMO_TASKS 4
#define RR_DEMO_HISTORY 32
#define THREAD_STATE_HISTORY 16
static TCB threads[MAX_THREADS];
static volatile ThreadState state_history[MAX_THREADS][THREAD_STATE_HISTORY];
static volatile uint8_t state_history_count[MAX_THREADS];
static volatile uint32_t thread_wake_ticks[MAX_THREADS];
static const char timer_wait_reason[] = "timer";
static volatile int current_tid = 0;
static volatile uint32_t system_ticks = 0;
static uint32_t quantum_ticks = 0;
static volatile bool rr_demo_active = false;
static volatile int rr_demo_finished;
static volatile int rr_demo_tids[RR_DEMO_TASKS];
static volatile uint32_t rr_task_ticks[MAX_THREADS];
static volatile uint32_t rr_history_tid[RR_DEMO_HISTORY];
static volatile uint32_t rr_history_quantum[RR_DEMO_HISTORY];
static volatile uint32_t rr_history_count = 0;
static uint32_t rr_dynamic_bursts[RR_DEMO_TASKS] = { 5, 8, 4, 10 };

static int rr_demo_index(int tid) {
    for (int i = 0; i < RR_DEMO_TASKS; i++) {
        if (rr_demo_tids[i] == tid) return i;
    }
    return -1;
}

static void rr_record_quantum(int tid, uint32_t ticks) {
    if (rr_history_count < RR_DEMO_HISTORY) {
        rr_history_tid[rr_history_count] = (uint32_t)tid;
        rr_history_quantum[rr_history_count] = ticks;
        rr_history_count++;
    }
}

static void set_thread_state(int tid, ThreadState state) {
    if (tid < 0 || tid >= MAX_THREADS) return;
    if (threads[tid].state != state) {
        if (state_history_count[tid] >= THREAD_STATE_HISTORY) {
            for (int j = 1; j < THREAD_STATE_HISTORY; j++) {
                state_history[tid][j - 1] = state_history[tid][j];
            }
            state_history_count[tid] = THREAD_STATE_HISTORY - 1;
        }
        state_history[tid][state_history_count[tid]++] = state;
    }
    threads[tid].state = state;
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
    for (int i = 0; i < MAX_THREADS; i++) {
        threads[i].active = false;
        threads[i].state = THREAD_TERMINATED;
        state_history_count[i] = 0;
        thread_wake_ticks[i] = 0;
        threads[i].name[0] = '\0';
        threads[i].wait_reason = "-";
    }
    threads[0].tid = 0;
    strcpy(threads[0].name, "Shell_Utama");
    set_thread_state(0, THREAD_RUNNING);
    threads[0].active = true;
    threads[0].wait_reason = "-";
    current_tid = 0;
    quantum_ticks = 0;
}

int thread_create(const char* name, void (*entry)(void)) {
    asm volatile("cli");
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
    thread_wake_ticks[slot] = 0;
    set_thread_state(slot, THREAD_NEW);
    threads[slot].wait_reason = "-";

    uint32_t* sp = (uint32_t*)(threads[slot].stack + sizeof(threads[slot].stack));
    *(--sp) = (uint32_t)thread_exit;
    *(--sp) = 0x00000202;
    *(--sp) = 0x08;
    *(--sp) = (uint32_t)entry;

    for (int r = 0; r < 8; r++) {
        *(--sp) = 0;
    }

    threads[slot].esp = (uint32_t)sp;
    set_thread_state(slot, THREAD_READY);
    threads[slot].active = true;
    asm volatile("sti");
    return slot;
}

static uint32_t schedule_next(uint32_t old_esp) {
    threads[current_tid].esp = old_esp;
    if (threads[current_tid].state == THREAD_RUNNING) {
        set_thread_state(current_tid, THREAD_READY);
    }

    int next = current_tid;
    for (int i = 1; i <= MAX_THREADS; i++) {
        int idx = (current_tid + i) % MAX_THREADS;
        if (threads[idx].active && threads[idx].state == THREAD_READY) {
            next = idx;
            break;
        }
    }

    current_tid = next;
    set_thread_state(current_tid, THREAD_RUNNING);
    quantum_ticks = 0;
    return threads[current_tid].esp;
}

static void wake_sleeping_threads(void) {
    for (int i = 1; i < MAX_THREADS; i++) {
        if (threads[i].active && threads[i].state == THREAD_WAITING &&
            threads[i].wait_reason == timer_wait_reason &&
            (int32_t)(system_ticks - thread_wake_ticks[i]) >= 0) {
            set_thread_state(i, THREAD_READY);
            threads[i].wait_reason = "-";
        }
    }
}

// IRQ0: satu tick PIT = 10 ms. Quantum tetap 3 tick (30 ms).
uint32_t timer_handler_c(uint32_t old_esp) {
    system_ticks++;
    outb(0x20, 0x20);
    wake_sleeping_threads();

    if (!threads[current_tid].active || threads[current_tid].state != THREAD_RUNNING) {
        return schedule_next(old_esp);
    }

    int demo_index = rr_demo_active ? rr_demo_index(current_tid) : -1;
    uint32_t quantum_limit = RR_QUANTUM_TICKS;
    quantum_ticks++;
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
    if ((eflags & 0x200) == 0 || ticks <= 0 || current_tid == 0) {
        return;
    }

    asm volatile("cli");
    thread_wake_ticks[current_tid] = system_ticks + (uint32_t)ticks;
    threads[current_tid].wait_reason = timer_wait_reason;
    set_thread_state(current_tid, THREAD_WAITING);
    asm volatile("sti");
    thread_yield();
}

static const char* state_to_str(ThreadState s) {
    switch (s) {
        case THREAD_NEW: return "NEW";
        case THREAD_READY: return "READY";
        case THREAD_RUNNING: return "RUNNING";
        case THREAD_WAITING: return "WAITING";
        case THREAD_TERMINATED: return "TERMINATED";
        default: return "UNKNOWN";
    }
}

void cmd_threads(void) {
    kprint("=== DAFTAR KERNEL THREAD (ROUND-ROBIN SCHEDULER) ===\n");
    kprint("TID | NAMA THREAD          | STATUS     | KETERANGAN\n");
    kprint("----+----------------------+------------+--------------------\n");
    for (int i = 0; i < MAX_THREADS; i++) {
        if (threads[i].name[0] != '\0') {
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
            m->owner_tid = current_tid;
            set_thread_state(current_tid, THREAD_RUNNING);
            threads[current_tid].wait_reason = "-";
            asm volatile("sti");
            return;
        }
        set_thread_state(current_tid, THREAD_WAITING);
        threads[current_tid].wait_reason = m->name;
        asm volatile("sti");
        thread_yield();
    }
}

void mutex_unlock(Mutex* m) {
    asm volatile("cli");
    if (m->owner_tid == current_tid) {
        m->locked = 0;
        m->owner_tid = -1;
    }
    for (int i = 0; i < MAX_THREADS; i++) {
        if (threads[i].active && threads[i].state == THREAD_WAITING &&
            threads[i].wait_reason == m->name) {
            set_thread_state(i, THREAD_READY);
            threads[i].wait_reason = "-";
        }
    }
    asm volatile("sti");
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
        if (i % 5 == 0) {
            rr_dynamic_record_turn(current_tid, threads[current_tid].name,
                                   "RMW_YIELD:stok_promo", 1, 2, "READY");
            thread_yield();
        }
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

    kprint(use_mutex ? "[TEST RACE - DENGAN MUTEX] " : "[TEST RACE - TANPA MUTEX] ");
    kprint("Stok awal = 1000. Kasir 1 & Kasir 2 masing-masing potong 500...\n");

    thread_create("Kasir_1_Race", worker_kasir_race);
    thread_create("Kasir_2_Race", worker_kasir_race);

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
static void rr_demo_worker(void) {
    thread_sleep_ticks(1);
    while (1) {
        asm volatile("nop");
    }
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
    rr_demo_finished = 0;
    rr_demo_active = false;
    rr_history_count = 0;
    for (int i = 0; i < MAX_THREADS; i++) {
        rr_task_ticks[i] = 0;
    }
    for (int i = 0; i < RR_DEMO_TASKS; i++) rr_demo_tids[i] = -1;

    kprint("[DEMO ROUND-ROBIN] Thread kernel berjalan dengan PIT; quantum 3 tick, kebutuhan CPU: A=5, B=8, C=4, D=10 tick.\n");
    for (int i = 0; i < 4; i++) {
        int tid = thread_create(names[i], entries[i]);
        if (tid < 0) {
            asm volatile("cli");
            rr_demo_active = false;
            for (int j = 0; j < created; j++) {
                int task_tid = rr_demo_tids[j];
                threads[task_tid].active = false;
                set_thread_state(task_tid, THREAD_TERMINATED);
                threads[task_tid].wait_reason = "-";
            }
            asm volatile("sti");
            kprint("[DEMO] Slot thread tidak cukup; task yang sudah dibuat dihentikan.\n");
            return;
        }
        rr_demo_tids[i] = tid;
        created++;
    }
    rr_demo_active = true;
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
        }
    }
    kprint("Quantum maksimum setiap giliran 3 tick (30 ms); task dijadwalkan oleh PIT hingga selesai.\n");
    kprint("[DEMO] Selesai.\n");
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
}