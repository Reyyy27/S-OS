// User-visible mutexes and a shared counter for synchronization demos.
// Mutexes sleep instead of spinning, so a process waiting for a lock does not
// waste CPU time. The counter is deliberately unprotected: race.c demonstrates
// lost updates when counter_get() and counter_set() are used without a mutex.

#include "types.h"
#include "defs.h"
#include "param.h"
#include "mmu.h"
#include "proc.h"
#include "spinlock.h"

#define NUSERMUTEX 8

struct user_mutex {
  int locked;
  int owner;
};

static struct spinlock user_mutex_guard;
static struct user_mutex user_mutexes[NUSERMUTEX];
static volatile int demo_counter;

void
umutex_init(void)
{
  int i;

  initlock(&user_mutex_guard, "user mutexes");
  for(i = 0; i < NUSERMUTEX; i++){
    user_mutexes[i].locked = 0;
    user_mutexes[i].owner = 0;
  }
  demo_counter = 0;
}

int
umutex_lock(int id)
{
  struct user_mutex *m;
  struct proc *p;

  if(id < 0 || id >= NUSERMUTEX)
    return -1;

  p = myproc();
  m = &user_mutexes[id];

  acquire(&user_mutex_guard);
  while(m->locked){
    if(p->killed){
      release(&user_mutex_guard);
      return -1;
    }
    sleep(m, &user_mutex_guard);
  }

  m->locked = 1;
  m->owner = p->pid;
  release(&user_mutex_guard);
  return 0;
}

int
umutex_unlock(int id)
{
  struct user_mutex *m;

  if(id < 0 || id >= NUSERMUTEX)
    return -1;

  m = &user_mutexes[id];
  acquire(&user_mutex_guard);
  if(!m->locked || m->owner != myproc()->pid){
    release(&user_mutex_guard);
    return -1;
  }

  m->locked = 0;
  m->owner = 0;
  wakeup(m);
  release(&user_mutex_guard);
  return 0;
}

void
umutex_proc_exit(int pid)
{
  int i;

  acquire(&user_mutex_guard);
  for(i = 0; i < NUSERMUTEX; i++){
    if(user_mutexes[i].locked && user_mutexes[i].owner == pid){
      user_mutexes[i].locked = 0;
      user_mutexes[i].owner = 0;
      wakeup(&user_mutexes[i]);
    }
  }
  release(&user_mutex_guard);
}

int
counter_get(void)
{
  return demo_counter;
}

void
counter_set(int value)
{
  demo_counter = value;
}
