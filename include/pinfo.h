// pinfo.h - struktur data bersama kernel dan program user untuk
// (1) tabel status proses (syscall psinfo) dan
// (2) log context switch (syscall trace).
// Dibuat oleh Anggota B (ketentuan 2 dan 3).

// Status proses menurut PDF tugas besar.
// Pemetaan dari status xv6:
//   EMBRYO   -> PS_NEW         (proses sedang dibuat, di allocproc/fork)
//   RUNNABLE -> PS_READY       (siap, menunggu giliran CPU)
//   RUNNING  -> PS_RUNNING     (sedang memakai CPU)
//   SLEEPING -> PS_WAITING     (menunggu sleep/wait/I-O)
//   ZOMBIE   -> PS_TERMINATED  (sudah exit, menunggu wait() dari induk)
#define PS_NEW         0
#define PS_READY       1
#define PS_RUNNING     2
#define PS_WAITING     3
#define PS_TERMINATED  4

struct pinfo {
  int  pid;
  int  ppid;           // pid induk (0 jika tidak ada)
  char name[16];
  int  state;          // PS_NEW .. PS_TERMINATED
  uint switches;       // berapa kali proses ini diberi CPU oleh scheduler
  uint preempts;       // berapa kali proses ini dipaksa lepas CPU oleh timer
};

// Alasan sebuah proses melepas CPU (dicatat di log context switch).
#define WHY_NONE   0
#define WHY_TIMER  1   // RUNNING -> READY   : preemption oleh timer interrupt
#define WHY_SLEEP  2   // RUNNING -> WAITING : proses memblokir diri (sleep)
#define WHY_EXIT   3   // RUNNING -> TERMINATED

// Jenis kejadian di log.
#define EV_FORK    1   // proses baru: NEW -> READY
#define EV_SWITCH  2   // context switch: from -> to

// Perintah untuk syscall trace(cmd, buf, max).
#define TRACE_OFF    0
#define TRACE_ON     1   // kosongkan log lalu mulai merekam
#define TRACE_READ   2   // salin log ke buf, kembalikan jumlah kejadian

struct tevent {
  uint tick;           // nilai timer tick saat kejadian
  int  cpu;
  int  type;           // EV_FORK atau EV_SWITCH
  int  from;           // EV_FORK: pid induk; EV_SWITCH: pid yang dilepas (0 = idle)
  int  to;             // EV_FORK: pid anak;  EV_SWITCH: pid yang diberi CPU
  int  why;            // EV_SWITCH: WHY_* alasan 'from' melepas CPU
  char fname[16];      // nama proses 'from'
  char tname[16];      // nama proses 'to'
};
