// ps - tampilkan tabel proses S-OS dengan pemetaan status xv6 -> status PDF.
// Dibuat oleh Anggota B (ketentuan 2 dan 3).
//
//   EMBRYO   -> New          RUNNABLE -> Ready      RUNNING -> Running
//   SLEEPING -> Waiting      ZOMBIE   -> Terminated
//
// Kolom SWITCH  = berapa kali proses diberi CPU oleh scheduler.
// Kolom PREEMPT = berapa kali proses dipaksa lepas CPU oleh timer interrupt
//                 (proses tidak memanggil yield sendiri).

#include "types.h"
#include "stat.h"
#include "user.h"
#include "pinfo.h"

#define MAXP 64

static struct pinfo pi[MAXP];

static char *pdfname[] = { "New", "Ready", "Running", "Waiting", "Terminated" };
static char *xv6name[] = { "EMBRYO", "RUNNABLE", "RUNNING", "SLEEPING", "ZOMBIE" };

// Penyusun satu baris teks agar ditulis dengan SATU write()
// (printf xv6 menulis per karakter, sehingga baris bisa tercampur
// dengan keluaran proses lain).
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

int
main(int argc, char *argv[])
{
  int i, n, cnt[5] = {0, 0, 0, 0, 0};

  n = psinfo(pi, MAXP);
  if(n < 0){
    printf(2, "ps: psinfo gagal\n");
    exit();
  }

  ls_("S-OS process table (tick="); li(uptime()); ls_(")"); flush();
  ls_("PID"); col(5); ls_("PPID"); col(11); ls_("NAME"); col(24);
  ls_("STATE"); col(37); ls_("XV6"); col(48); ls_("SWITCH"); col(56);
  ls_("PREEMPT"); flush();

  for(i = 0; i < n; i++){
    li(pi[i].pid); col(5);
    li(pi[i].ppid); col(11);
    ls_(pi[i].name); col(24);
    ls_(pdfname[pi[i].state]); col(37);
    ls_(xv6name[pi[i].state]); col(48);
    li(pi[i].switches); col(56);
    li(pi[i].preempts); flush();
    cnt[pi[i].state]++;
  }

  ls_("Total "); li(n); ls_(" proses: New="); li(cnt[PS_NEW]);
  ls_(" Ready="); li(cnt[PS_READY]);
  ls_(" Running="); li(cnt[PS_RUNNING]);
  ls_(" Waiting="); li(cnt[PS_WAITING]);
  ls_(" Terminated="); li(cnt[PS_TERMINATED]);
  flush();
  exit();
}
