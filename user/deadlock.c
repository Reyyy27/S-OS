// Demonstrate circular-wait deadlock and prevent it with a global lock order.
#include "types.h"
#include "user.h"

#define LOCK_A 1
#define LOCK_B 2

static void
worker_deadlock(int first, int second, int readyfd, int gatefd)
{
  char token = 'R';

  if(mutex_lock(first) < 0)
    exit();

  if(write(readyfd, &token, 1) != 1)
    exit();
  if(read(gatefd, &token, 1) != 1)
    exit();
  close(readyfd);
  close(gatefd);

  if(mutex_lock(second) < 0)
    exit();

  mutex_unlock(second);
  mutex_unlock(first);
  exit();
}

static void
run_deadlock_demo(void)
{
  int ready[2];
  int gate[2];
  int pid_a, pid_b;
  char token;

  if(pipe(ready) < 0 || pipe(gate) < 0){
    printf(1, "deadlock: pipe creation failed\n");
    exit();
  }

  pid_a = fork();
  if(pid_a < 0){
    printf(1, "deadlock: first fork failed\n");
    exit();
  }
  if(pid_a == 0){
    close(ready[0]);
    close(gate[1]);
    worker_deadlock(LOCK_A, LOCK_B, ready[1], gate[0]);
  }

  pid_b = fork();
  if(pid_b < 0){
    close(ready[0]);
    close(ready[1]);
    close(gate[0]);
    close(gate[1]);
    kill(pid_a);
    wait();
    printf(1, "deadlock: second fork failed\n");
    exit();
  }
  if(pid_b == 0){
    close(ready[0]);
    close(gate[1]);
    worker_deadlock(LOCK_B, LOCK_A, ready[1], gate[0]);
  }

  close(ready[1]);
  close(gate[0]);

  if(read(ready[0], &token, 1) != 1 ||
     read(ready[0], &token, 1) != 1){
    printf(1, "deadlock: worker synchronization failed\n");
    kill(pid_a);
    kill(pid_b);
    close(ready[0]);
    close(gate[1]);
    wait();
    wait();
    exit();
  }
  close(ready[0]);

  token = 'G';
  write(gate[1], &token, 1);
  write(gate[1], &token, 1);
  close(gate[1]);

  sleep(10);
  printf(1, "\n=== DEADLOCK DEMO ===\n");
  printf(1, "Process A holds mutex %d and waits for mutex %d.\n", LOCK_A, LOCK_B);
  printf(1, "Process B holds mutex %d and waits for mutex %d.\n", LOCK_B, LOCK_A);
  printf(1, "Circular wait formed: both processes are blocked.\n");
  printf(1, "Cleaning up the demo processes...\n");

  kill(pid_a);
  kill(pid_b);
  wait();
  wait();
  printf(1, "Deadlock demo cleaned up; the shell remains usable.\n\n");
}

static void
worker_ordered(char name)
{
  if(mutex_lock(LOCK_A) < 0)
    exit();

  sleep(2);

  if(mutex_lock(LOCK_B) < 0){
    mutex_unlock(LOCK_A);
    exit();
  }

  printf(1, "Worker %c acquired mutexes %d then %d.\n",
         name, LOCK_A, LOCK_B);
  sleep(1);
  mutex_unlock(LOCK_B);
  mutex_unlock(LOCK_A);
  exit();
}

static void
run_deadlock_fix(void)
{
  int pid_a, pid_b;

  printf(1, "\n=== DEADLOCK PREVENTION ===\n");
  printf(1, "Rule: every process acquires mutex %d before mutex %d.\n",
         LOCK_A, LOCK_B);

  pid_a = fork();
  if(pid_a < 0){
    printf(1, "deadlock fix: first fork failed\n");
    exit();
  }
  if(pid_a == 0)
    worker_ordered('A');

  pid_b = fork();
  if(pid_b < 0){
    kill(pid_a);
    wait();
    printf(1, "deadlock fix: second fork failed\n");
    exit();
  }
  if(pid_b == 0)
    worker_ordered('B');

  wait();
  wait();
  printf(1, "PASS: both workers completed; circular wait was prevented.\n\n");
}

int
main(int argc, char *argv[])
{
  if(argc != 2){
    printf(1, "Usage: deadlock demo | deadlock fix\n");
    exit();
  }

  if(strcmp(argv[1], "demo") == 0)
    run_deadlock_demo();
  else if(strcmp(argv[1], "fix") == 0)
    run_deadlock_fix();
  else
    printf(1, "Usage: deadlock demo | deadlock fix\n");

  exit();
}
