// tasks - demo dua tugas berbeda dan perubahan status prosesnya.
// Dibuat oleh Anggota B (ketentuan 2).
//
//   Tugas A "prima" : CPU-bound  - menghitung bilangan prima (tanpa syscall)
//   Tugas B "cetak" : I/O-bound  - tiap ronde: hitung sedikit, cetak, lalu
//                     MENUNGGU token dari induk lewat pipe (read memblokir
//                     -> SLEEPING = Waiting sampai induk menulis ke pipe)
//
// Induk memotret tabel proses secara berkala (syscall psinfo), memetakan
// status xv6 ke New/Ready/Running/Waiting/Terminated, dan baru memanggil
// wait() setelah kedua anak berstatus Terminated (ZOMBIE) agar status itu
// sempat terlihat. Status New (EMBRYO) hanya sesaat di dalam fork(), jadi
// dibuktikan lewat log kernel (syscall trace): kejadian "NEW -> READY".

#include "types.h"
#include "stat.h"
#include "user.h"
#include "pinfo.h"

#define MAXP        64
#define PRIME_LIMIT 700000   // beban tugas A (atur agar A berjalan puluhan tick)
#define ROUNDS      4        // ronde tugas B
#define SNAP_EVERY  10       // tick antar potret

static struct pinfo pi[MAXP];
static struct tevent ev[256];

static char *pdfname[] = { "New", "Ready", "Running", "Waiting", "Terminated" };
static char *xv6name[] = { "EMBRYO", "RUNNABLE", "RUNNING", "SLEEPING", "ZOMBIE" };

static char line[128];
static int ln;

static void lc(char c) { if(ln < 127) line[ln++] = c; }
static void ls_(char *s) { while(*s) lc(*s++); }
static void li(int v)
{
  char t[12];
  int i = 0;
  if(v < 0){ lc('-'); v = -v; }
  if(v == 0) t[i++] = '0';
  while(v > 0){ t[i++] = '0' + v % 10; v /= 10; }
  while(i > 0) lc(t[--i]);
}
static void col(int c) { do lc(' '); while(ln < c); }
static void flush(void) { lc('\n'); write(1, line, ln); ln = 0; }

static int
isprime(int n)
{
  int d;
  if(n < 2) return 0;
  for(d = 2; d * d <= n; d++)
    if(n % d == 0) return 0;
  return 1;
}

// Tugas A: CPU-bound. Tidak memanggil yield/sleep sama sekali; satu-satunya
// alasan ia berhenti sementara adalah timer interrupt (preemption).
static void
task_prima(void)
{
  int n, cnt = 0;

  ls_("[A prima] mulai: hitung bilangan prima < "); li(PRIME_LIMIT); flush();
  for(n = 2; n < PRIME_LIMIT; n++)
    cnt += isprime(n);
  ls_("[A prima] selesai: ada "); li(cnt); ls_(" bilangan prima"); flush();
  exit();
}

// Tugas B: I/O-bound. Setelah tiap ronde ia memblokir di read(pipe) sampai
// induk mengirim token, jadi berstatus Waiting (SLEEPING) di antara ronde.
static void
task_cetak(int rfd)
{
  int r, k, sum;
  char c;

  for(r = 1; r <= ROUNDS; r++){
    sum = 0;
    for(k = 0; k < 20000; k++)
      sum += k % 7;
    ls_("[B cetak] ronde "); li(r); ls_("/"); li(ROUNDS);
    ls_(" selesai (hitung="); li(sum); ls_("), menunggu token induk");
    flush();
    read(rfd, &c, 1);        // memblokir -> Waiting
  }
  ls_("[B cetak] selesai"); flush();
  exit();
}

static struct pinfo*
find(int n, int pid)
{
  int i;
  for(i = 0; i < n; i++)
    if(pi[i].pid == pid)
      return &pi[i];
  return 0;
}

static void
snapshot(int snapno, int me, int pa, int pb, int *done)
{
  int n, k, pids[3];
  struct pinfo *p;

  n = psinfo(pi, MAXP);
  pids[0] = me; pids[1] = pa; pids[2] = pb;
  *done = 0;

  ls_("--- Potret #"); li(snapno); ls_(" (tick "); li(uptime()); ls_(") ---");
  flush();
  ls_("PID"); col(5); ls_("NAME"); col(15); ls_("STATE (PDF)"); col(30);
  ls_("STATE (xv6)"); col(43); ls_("SWITCH"); col(51); ls_("PREEMPT");
  flush();
  for(k = 0; k < 3; k++){
    p = find(n, pids[k]);
    if(p == 0)
      continue;
    li(p->pid); col(5);
    ls_(k == 1 ? "A prima" : k == 2 ? "B cetak" : "induk"); col(15);
    ls_(pdfname[p->state]); col(30);
    ls_(xv6name[p->state]); col(43);
    li(p->switches); col(51);
    li(p->preempts); flush();
    if(k > 0 && p->state == PS_TERMINATED)
      (*done)++;
  }
}

int
main(int argc, char *argv[])
{
  int me, pa, pb, done, snapno, n, i, tokens;
  int fd[2];

  me = getpid();
  ls_("=== tasks: dua tugas berbeda (A = CPU-bound, B = I/O-bound) ===");
  flush();

  trace(TRACE_ON, 0, 0);   // rekam kejadian fork untuk bukti status New

  if(pipe(fd) < 0){ printf(2, "tasks: pipe gagal\n"); exit(); }

  pa = fork();
  if(pa < 0){ printf(2, "tasks: fork gagal\n"); exit(); }
  if(pa == 0){
    close(fd[0]); close(fd[1]);
    task_prima();
  }

  pb = fork();
  if(pb < 0){ printf(2, "tasks: fork gagal\n"); exit(); }
  if(pb == 0){
    close(fd[1]);            // B hanya membaca
    task_cetak(fd[0]);
  }
  close(fd[0]);              // induk hanya menulis token

  // Potret berkala sampai kedua anak Terminated (ZOMBIE, belum di-wait).
  snapno = 1;
  tokens = 0;
  for(;;){
    snapshot(snapno++, me, pa, pb, &done);
    if(done == 2)
      break;
    if(tokens < ROUNDS){     // bangunkan B untuk satu ronde lagi
      write(fd[1], "x", 1);
      tokens++;
    }
    sleep(SNAP_EVERY);
  }
  close(fd[1]);

  // Sekarang kedua anak ZOMBIE. wait() membersihkannya.
  wait();
  wait();
  n = psinfo(pi, MAXP);
  ls_("Setelah wait(): pid "); li(pa); ls_(find(n, pa) ? " masih ada" : " sudah dibersihkan");
  ls_(", pid "); li(pb); ls_(find(n, pb) ? " masih ada" : " sudah dibersihkan");
  flush();

  // Bukti status New: log pembuatan proses (EMBRYO -> RUNNABLE).
  n = trace(TRACE_READ, ev, 256);
  trace(TRACE_OFF, 0, 0);
  ls_("--- Log kernel: pembuatan proses (New -> Ready) ---"); flush();
  for(i = 0; i < n; i++){
    if(ev[i].type != EV_FORK)
      continue;
    ls_("tick "); li(ev[i].tick); ls_(" cpu"); li(ev[i].cpu);
    ls_(": pid "); li(ev[i].to); ls_(" dibuat oleh pid "); li(ev[i].from);
    ls_(": New (EMBRYO) -> Ready (RUNNABLE)");
    flush();
  }
  exit();
}
