// schedlog - bukti preemptive scheduling: log context switch dari kernel.
// Dibuat oleh Anggota B (ketentuan 3).
//
// Dua tugas CPU-bound yang BERBEDA dijalankan bersamaan:
//   Tugas P "prima"   : menghitung bilangan prima (pembagian berulang)
//   Tugas K "kuadrat" : menjumlahkan i*i modulo (aritmetika murni)
// Keduanya tidak pernah memanggil yield() atau sleep(). Jika log kernel tetap
// menunjukkan pergantian P <-> K dengan alasan TIMER, berarti pergantian itu
// dipaksa oleh timer interrupt (preemption), bukan kerja sama proses.
//
// Disarankan: make qemu-nox CPUS=1  (satu CPU, pergantian paling jelas)
//
// Pemakaian:  schedlog         (tampilkan 30 kejadian pertama + ringkasan)
//             schedlog all     (tampilkan semua kejadian)

#include "types.h"
#include "stat.h"
#include "user.h"
#include "pinfo.h"

#define PRIME_LIMIT 1200000   // beban tugas P (naikkan jika quantum besar)
#define SQ_ROUNDS   120000000 // beban tugas K
#define SHOW_FIRST  30

static struct tevent ev[256];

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

static void
task_prima(void)
{
  int n, cnt = 0;
  for(n = 2; n < PRIME_LIMIT; n++)
    cnt += isprime(n);
  ls_("[P prima]   selesai, jumlah prima = "); li(cnt); flush();
  exit();
}

static void
task_kuadrat(void)
{
  int i;
  uint s = 0;
  for(i = 1; i <= SQ_ROUNDS; i++)
    s = (s + (uint)i * (uint)i) % 1000003;
  ls_("[K kuadrat] selesai, hasil = "); li((int)s); flush();
  exit();
}

// Anak hasil fork belum exec, jadi nama di kernel masih 'schedlog'.
// Untuk keterbacaan, tampilkan peran tiap pid.
static int gpp, gpk, gme;
static void
lpid(int pid)
{
  li(pid);
  ls_(pid == 0 ? " (idle)" : pid == gpp ? " (P prima)" :
      pid == gpk ? " (K kuadrat)" : pid == gme ? " (induk)" : " (?)");
}

static char*
whystr(int w)
{
  if(w == WHY_TIMER) return "TIMER  (Running -> Ready, dipaksa timer)";
  if(w == WHY_SLEEP) return "SLEEP  (Running -> Waiting)";
  if(w == WHY_EXIT)  return "EXIT   (Running -> Terminated)";
  return "-";
}

int
main(int argc, char *argv[])
{
  int pp, pk, n, i, shown, showall;
  int nswitch = 0, ntimer = 0, nsleep = 0, nexit = 0, nself = 0;
  int ncpu[8] = {0};
  int prevtimer = -1, gap, gmin = 1000000, gmax = 0;

  showall = (argc > 1 && argv[1][0] == 'a');

  ls_("=== schedlog: dua tugas CPU-bound, tanpa yield/sleep ==="); flush();
  ls_("P = prima (pembagian), K = kuadrat (aritmetika). Induk menunggu di wait()."); flush();

  gme = getpid();
  trace(TRACE_ON, 0, 0);

  pp = fork();
  if(pp < 0){ printf(2, "schedlog: fork gagal\n"); exit(); }
  if(pp == 0)
    task_prima();

  pk = fork();
  if(pk < 0){ printf(2, "schedlog: fork gagal\n"); exit(); }
  if(pk == 0)
    task_kuadrat();

  wait();
  wait();

  gpp = pp; gpk = pk;
  trace(TRACE_OFF, 0, 0);
  n = trace(TRACE_READ, ev, 256);

  ls_("pid P = "); li(pp); ls_(", pid K = "); li(pk);
  ls_(", jumlah kejadian log = "); li(n); flush();
  ls_("#"); col(4); ls_("tick"); col(11); ls_("cpu"); col(16);
  ls_("kejadian"); flush();

  shown = 0;
  for(i = 0; i < n; i++){
    if(ev[i].type == EV_SWITCH){
      nswitch++;
      if(ev[i].why == WHY_TIMER){
        ntimer++;
        if(prevtimer >= 0){
          gap = ev[i].tick - prevtimer;
          if(gap < gmin) gmin = gap;
          if(gap > gmax) gmax = gap;
        }
        prevtimer = ev[i].tick;
      } else
        prevtimer = -1;
      if(ev[i].why == WHY_SLEEP) nsleep++;
      if(ev[i].why == WHY_EXIT)  nexit++;
      if(ev[i].from == ev[i].to) nself++;
      if(ev[i].cpu >= 0 && ev[i].cpu < 8) ncpu[ev[i].cpu]++;
    }
    if(!showall && shown >= SHOW_FIRST)
      continue;
    shown++;
    li(i); col(4); li(ev[i].tick); col(11); li(ev[i].cpu); col(16);
    if(ev[i].type == EV_FORK){
      ls_("FORK    pid "); lpid(ev[i].to); ls_(" lahir dari pid ");
      lpid(ev[i].from); ls_(": New -> Ready");
    } else {
      ls_("SWITCH  pid "); lpid(ev[i].from);
      ls_(" -> pid "); lpid(ev[i].to);
      ls_("  alasan: "); ls_(whystr(ev[i].why));
    }
    flush();
  }
  if(!showall && n > SHOW_FIRST){
    ls_("... ("); li(n - SHOW_FIRST); ls_(" kejadian lain; jalankan 'schedlog all' untuk semuanya)");
    flush();
  }

  ls_("--- Ringkasan ---"); flush();
  ls_("context switch total       : "); li(nswitch); flush();
  ls_("  karena TIMER (preemption): "); li(ntimer); flush();
  ls_("  karena SLEEP (Waiting)   : "); li(nsleep); flush();
  ls_("  karena EXIT (Terminated) : "); li(nexit); flush();
  ls_("  (dispatch ke proses yang sama: "); li(nself);
  ls_(", tidak ada proses Ready lain)"); flush();
  for(i = 0; i < 8; i++)
    if(ncpu[i]){
      ls_("  dijadwalkan di cpu"); li(i); ls_("      : "); li(ncpu[i]); flush();
    }
  if(gmax > 0){
    ls_("selang tick antar preemption berurutan: min "); li(gmin);
    ls_(", maks "); li(gmax); ls_("  (kira-kira = QUANTUM di include/proc.h)"); flush();
  }
  ls_("P dan K tidak memanggil yield()/sleep(): pergantian bertanda TIMER dipaksa timer interrupt."); flush();
  exit();
}
