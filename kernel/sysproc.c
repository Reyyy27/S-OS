#include "types.h"
#include "x86.h"
#include "defs.h"
#include "date.h"
#include "param.h"
#include "memlayout.h"
#include "mmu.h"
#include "proc.h"
#include "pinfo.h"

int
sys_fork(void)
{
  return fork();
}

int
sys_exit(void)
{
  exit();
  return 0;  // not reached
}

int
sys_wait(void)
{
  return wait();
}

int
sys_kill(void)
{
  int pid;

  if(argint(0, &pid) < 0)
    return -1;
  return kill(pid);
}

int
sys_getpid(void)
{
  return myproc()->pid;
}

int
sys_sbrk(void)
{
  int addr;
  int n;

  if(argint(0, &n) < 0)
    return -1;
  addr = myproc()->sz;
  if(growproc(n) < 0)
    return -1;
  return addr;
}

int
sys_sleep(void)
{
  int n;
  uint ticks0;

  if(argint(0, &n) < 0)
    return -1;
  acquire(&tickslock);
  ticks0 = ticks;
  while(ticks - ticks0 < n){
    if(myproc()->killed){
      release(&tickslock);
      return -1;
    }
    sleep(&ticks, &tickslock);
  }
  release(&tickslock);
  return 0;
}

// return how many clock tick interrupts have occurred
// since start.
int
sys_uptime(void)
{
  uint xticks;

  acquire(&tickslock);
  xticks = ticks;
  release(&tickslock);
  return xticks;
}

int
sys_shutdown(void)
{
  outb(0xf4, 0x10);
  return 0;
}

int
sys_mutex_lock(void)
{
  int id;

  if(argint(0, &id) < 0)
    return -1;
  return umutex_lock(id);
}

int
sys_mutex_unlock(void)
{
  int id;

  if(argint(0, &id) < 0)
    return -1;
  return umutex_unlock(id);
}

int
sys_counter_get(void)
{
  return counter_get();
}

int
sys_counter_set(void)
{
  int value;

  if(argint(0, &value) < 0)
    return -1;
  counter_set(value);
  return 0;
}

// [S-OS | Anggota B]
// int psinfo(struct pinfo *buf, int max)
int
sys_psinfo(void)
{
  char *buf;
  int max;

  if(argint(1, &max) < 0 || max < 0)
    return -1;
  if(argptr(0, &buf, max * sizeof(struct pinfo)) < 0)
    return -1;
  return procinfo((struct pinfo*)buf, max);
}

// int trace(int cmd, struct tevent *buf, int max)
//   cmd = TRACE_ON / TRACE_OFF : buf dan max diabaikan
//   cmd = TRACE_READ           : salin log ke buf
int
sys_trace(void)
{
  int cmd, max;
  char *buf;

  if(argint(0, &cmd) < 0)
    return -1;
  if(cmd == TRACE_READ){
    if(argint(2, &max) < 0 || max < 0)
      return -1;
    if(argptr(1, &buf, max * sizeof(struct tevent)) < 0)
      return -1;
    return traceread((struct tevent*)buf, max);
  }
  return tracectl(cmd);
}
