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
static TCB threads[MAX_THREADS];
static int current_tid = 0;
static volatile uint32_t system_ticks = 0;

static void thread_exit(void) {
    asm volatile("cli");
    threads[current_tid].state = THREAD_TERMINATED;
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
        threads[i].wait_reason = "-";
    }
    // Thread 0 adalah Shell / Kernel Main saat ini
    threads[0].tid = 0;
    strcpy(threads[0].name, "Shell_Utama");
    threads[0].state = THREAD_RUNNING;
    threads[0].active = true;
    threads[0].wait_reason = "-";
    current_tid = 0;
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
    threads[slot].state = THREAD_NEW;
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
    threads[slot].state = THREAD_READY;
    threads[slot].active = true;
    asm volatile("sti");
    return slot;
}

// Dipanggil dari irq0_stub / isr80_stub
uint32_t timer_handler_c(uint32_t old_esp) {
    system_ticks++;
    outb(0x20, 0x20); // Send EOI ke Master PIC

    threads[current_tid].esp = old_esp;
    if (threads[current_tid].state == THREAD_RUNNING) {
        threads[current_tid].state = THREAD_READY;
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
    threads[current_tid].state = THREAD_RUNNING;
    return threads[current_tid].esp;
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
        if (threads[i].active || threads[i].tid == i) {
            if (!threads[i].active && i > 2) continue;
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
            threads[current_tid].state = THREAD_RUNNING;
            threads[current_tid].wait_reason = "-";
            asm volatile("sti");
            return;
        }
        // Tandai status WAITING agar terlihat saat command 'threads' dipanggil!
        threads[current_tid].state = THREAD_WAITING;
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
            threads[i].state = THREAD_READY;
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
// PENGUJIAN DEADLOCK & SOLUSI (Syarat 5)
// ==========================================
static Mutex mutex_edc;
static Mutex mutex_printer;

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
    mutex_init(&mutex_edc, "mutex_edc");
    mutex_init(&mutex_printer, "mutex_printer");

    kprint("[SIMULASI DEADLOCK] Menjalankan Kasir 1 & Kasir 2 dengan urutan kunci berlawanan...\n");
    thread_create("Kasir1_DL", kasir1_deadlock);
    thread_create("Kasir2_DL", kasir2_deadlock);

    thread_sleep_ticks(15);
    term_set_color(14, 0); // Kuning
    kprint("[INFO] Kedua kasir kini saling menunggu (DEADLOCK)! Ketik 'threads' untuk cek status WAITING.\n");
    term_set_color(15, 0);
}

static volatile int fix_done = 0;

static void kasir_ordered_lock(void) {
    // SOLUSI: Lock Ordering (Semua thread WAJIB kunci mutex_edc dulu, baru mutex_printer)
    mutex_lock(&mutex_edc);
    mutex_lock(&mutex_printer);
    kprint("  [Kasir] Berhasil mengunci EDC -> Printer -> Transaksi selesai!\n");
    mutex_unlock(&mutex_printer);
    mutex_unlock(&mutex_edc);
    fix_done++;
}

void cmd_fix_deadlock(void) {
    // Reset mutex untuk demonstrasi solusi
    mutex_init(&mutex_edc, "mutex_edc");
    mutex_init(&mutex_printer, "mutex_printer");
    fix_done = 0;

    kprint("[SOLUSI DEADLOCK - LOCK ORDERING] Kedua kasir wajib kunci EDC dulu baru Printer...\n");
    thread_create("Kasir1_Fix", kasir_ordered_lock);
    thread_create("Kasir2_Fix", kasir_ordered_lock);

    while (fix_done < 2) {
        thread_yield();
    }
    term_set_color(10, 0);
    kprint("[SUKSES] Tidak terjadi circular wait, kedua transaksi selesai lancar!\n");
    term_set_color(15, 0);
}
