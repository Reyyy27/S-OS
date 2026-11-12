// init: the initial user-level program

#include "types.h"
#include "stat.h"
#include "user.h"
#include "fcntl.h"

static void
show_help(void)
{
  printf(1, "\nSOS commands available in the shell:\n");
  printf(1, "  cat echo grep kill ln ls mkdir rm\n");
  printf(1, "  ps race schedlog tasks deadlock\n");
  printf(1, "  stressfs usertests wc zombie\n");
  printf(1, "  Usage: race nosync|sync; deadlock demo|fix; schedlog [all]\n");
  printf(1, "  Use cd <directory> to change directories.\n\n");
}

static void
start_shell(void)
{
  int pid, wpid;
  char *argv[] = { "sh", 0 };

  pid = fork();
  if(pid < 0){
    printf(1, "SOS: could not start shell\n");
    return;
  }
  if(pid == 0){
    exec("sh", argv);
    printf(1, "SOS: could not execute shell\n");
    exit();
  }
  while((wpid = wait()) >= 0 && wpid != pid)
    printf(1, "SOS: reaped orphan process\n");
}

int
main(void)
{
  char input[16];

  if(open("console", O_RDWR) < 0){
    mknod("console", 1, 1);
    open("console", O_RDWR);
  }
  dup(0);
  dup(0);

  for(;;){
    printf(1, "\n");
    printf(1, "  ____   ___  ____\n");
    printf(1, " / ___| / _ \\/ ___|\n");
    printf(1, " \\___ \\| (_) \\___ \\\n");
    printf(1, "  ___) |\\__, |___) |\n");
    printf(1, " |____/   /_/|____/\n");
    printf(1, " SOS - Simple Operating System\n\n");
    printf(1, "  1. Start shell\n");
    printf(1, "  2. System information\n");
    printf(1, "  3. Command help\n");
    printf(1, "  4. Exit SOS\n");
    printf(1, "Select an option: ");

    gets(input, sizeof(input));
    switch(atoi(input)){
    case 1:
      start_shell();
      break;
    case 2:
      printf(1, "\nSOS (xv6-based x86 system)\n");
      printf(1, "Uptime: %d ticks\n\n", uptime());
      break;
    case 3:
      show_help();
      break;
    case 4:
      shutdown();
      printf(1, "Exit is not supported by this emulator.\n");
      break;
    default:
      printf(1, "Invalid option. Choose 1, 2, 3, or 4.\n");
      break;
    }
  }
}
