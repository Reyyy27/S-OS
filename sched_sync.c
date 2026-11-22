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
#define THREAD_STATE_HISTORY 32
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
static const uint32_t rr_task_burst_ticks[RR_DEMO_TASKS] = { 5, 8, 4, 10 };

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
    if (threads[tid].state != state && state_history_count[tid] < THREAD_STATE_HISTORY) {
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
        threads[i].wait_reason = "-";
    }
    // Thread 0 adalah Shell / Kernel Main saat ini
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
    set_thread_state(slot, THREAD_NEW);
    threads[slot].wait_reason = "-";

    // Setup initial stack frame sesuai urutan popa + iret di irq0_stub
    uint32_t* sp = (uint32_t*)(threads[slot].stack + sizeof(threads[slot].stack));
    *(--sp) = (uint32_t)thread_exit; // Return address jika fungsi selesai
    *(--sp) = 0x00000202;            // EFLAGS (Interrupts Enabled IF=1)
    *(--sp) = 0x08;                  // CS (Kernel Code Segment)
    *(--sp) = (uint32_t)entry;       // EIP (Entry point thread)

    // Register untuk popa (EAX, ECX, EDX, EBX, ESP, EBP, ESI, EDI)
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

    // Round-Robin pemilihan thread berikutnya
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

// IRQ0: satu tick PIT = 10 ms. Thread diberi quantum tetap 3 tick (30 ms).
uint32_t timer_handler_c(uint32_t old_esp) {
    system_ticks++;
    outb(0x20, 0x20); // EOI ke Master PIC

    int demo_index = rr_demo_active ? rr_demo_index(current_tid) : -1;
    uint32_t quantum_limit = RR_QUANTUM_TICKS;
    quantum_ticks++;
    if (demo_index >= 0) {
        rr_task_ticks[current_tid]++;
        if (rr_task_ticks[current_tid] >= rr_task_burst_ticks[demo_index]) {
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

// int 0x80 untuk yield sukarela; tidak menambah hitungan tick PIT.
uint32_t yield_handler_c(uint32_t old_esp) {
    return schedule_next(old_esp);
}

void thread_yield(void) {
    asm volatile("int $0x80");
}

void thread_sleep_ticks(int ticks) {
    uint32_t target = system_ticks + (uint32_t)ticks;
    while (system_ticks < target) {
        thread_yield();
    }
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
        if (threads[i].active || threads[i].name[0] != '\0') {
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
                if (state_history_count[i] == THREAD_STATE_HISTORY) kprint(" -> ...");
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
        // Tandai status WAITING agar terlihat saat command 'threads' dipanggil!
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
    // Bangunkan thread yang sedang WAITING pada mutex ini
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

        // Operasi read-modify-write sengaja dipecah + yield untuk membuktikan race condition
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
        term_set_color(10, 0); // Hijau
        kprint(" -> [KONSISTEN / AMAN!]\n");
    } else {
        term_set_color(12, 0); // Merah
        kprint(" -> [DATA RUSAK / RACE CONDITION TERJADI!]\n");
    }
    term_set_color(15, 0);
}

// ==========================================
// DEMO ROUND-ROBIN TERLIHAT DI LAYAR
// ==========================================
static volatile int rr_demo_stop;

static void rr_demo_worker(void) {
    volatile uint32_t work = 0;
    // Timer IRQ menghentikan task setelah tiga quantum yang sudah ditetapkan.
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
    for (int i = 0; i < RR_DEMO_TASKS; i++) remaining[i] = rr_task_burst_ticks[i];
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
    kprint("Quantum maksimum setiap giliran 3 tick (30 ms); task selesai saat sisa CPU 0.\n");
    kprint("[DEMO] Selesai.\n");
}

// ==========================================
// PENGUJIAN DEADLOCK & SOLUSI (Syarat 5)
// ==========================================
static Mutex mutex_edc;
static Mutex mutex_printer;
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
    mutex_lock(&mutex_printer); // Terblokir selamanya!
    kprint("  [Kasir 1] Selesai transaksi.\n");
    mutex_unlock(&mutex_printer);
    mutex_unlock(&mutex_edc);
}

static void kasir2_deadlock(void) {
    mutex_lock(&mutex_printer);
    kprint("  [Kasir 2] Mengunci Printer Struk, mencoba mengambil Mesin EDC...\n");
    thread_sleep_ticks(5);
    mutex_lock(&mutex_edc); // Terblokir selamanya!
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
    term_set_color(14, 0); // Kuning
    kprint("[INFO] Kedua kasir kini saling menunggu (DEADLOCK)! Ketik 'threads' untuk cek status WAITING.\n");
    term_set_color(15, 0);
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

    term_set_color(10, 0);
    kprint("[SUKSES] Thread Kasir_DL dihentikan dan mutex direset. Ketik 'threads' untuk cek status TERMINATED.\n");
    term_set_color(15, 0);
}
