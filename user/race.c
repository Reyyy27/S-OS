// Demonstrate a lost-update race with and without a user-visible mutex.
#include "types.h"
#include "user.h"

#define ITERATIONS 100
#define RACE_MUTEX 0

static void
worker(int use_lock)
{
  int i;
  int value;

  for(i = 0; i < ITERATIONS; i++){
    if(use_lock && mutex_lock(RACE_MUTEX) < 0){
      printf(1, "race: mutex_lock failed\n");
      exit();
    }

    value = counter_get();
    sleep(1);
    counter_set(value + 1);

    if(use_lock && mutex_unlock(RACE_MUTEX) < 0){
      printf(1, "race: mutex_unlock failed\n");
      exit();
    }
  }
  exit();
}

int
main(int argc, char *argv[])
{
  int use_lock;
  int pid1, pid2;
  int result;

  if(argc != 2 || (strcmp(argv[1], "nosync") != 0 &&
                   strcmp(argv[1], "sync") != 0)){
    printf(1, "Usage: race nosync | race sync\n");
    exit();
  }

  use_lock = (strcmp(argv[1], "sync") == 0);
  counter_set(0);

  printf(1, "\n=== RACE CONDITION: %s ===\n",
         use_lock ? "WITH MUTEX" : "WITHOUT MUTEX");
  printf(1, "Two processes x %d increments\n", ITERATIONS);

  pid1 = fork();
  if(pid1 < 0){
    printf(1, "race: fork failed\n");
    exit();
  }
  if(pid1 == 0)
    worker(use_lock);

  pid2 = fork();
  if(pid2 < 0){
    kill(pid1);
    wait();
    printf(1, "race: second fork failed\n");
    exit();
  }
  if(pid2 == 0)
    worker(use_lock);

  wait();
  wait();
  result = counter_get();

  printf(1, "Expected counter : %d\n", ITERATIONS * 2);
  printf(1, "Actual counter   : %d\n", result);
  if(use_lock){
    if(result == ITERATIONS * 2)
      printf(1, "PASS: mutex keeps the shared counter consistent.\n\n");
    else
      printf(1, "FAIL: synchronized result is incorrect.\n\n");
  } else {
    if(result < ITERATIONS * 2)
      printf(1, "PASS: lost updates detected (race condition).\n\n");
    else
      printf(1, "NOTE: no lost update observed in this run; try again with CPUS=1.\n\n");
  }

  exit();
}
