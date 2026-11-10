#include "types.h"
#include "user.h"

int
main(void)
{
  printf(1, "\nS-OS shell commands:\n");
  printf(1, "  about      Show S-OS name, version, and team\n");
  printf(1, "  help       Show this command list\n");
  printf(1, "  meminfo    Show physical memory usage\n");
  printf(1, "  cat        Print file contents\n");
  printf(1, "  echo       Print text\n");
  printf(1, "  grep       Search text in files\n");
  printf(1, "  kill       Stop a process by PID\n");
  printf(1, "  ln         Create a file link\n");
  printf(1, "  ls         List directory contents\n");
  printf(1, "  mkdir      Create a directory\n");
  printf(1, "  rm         Remove a file\n");
  printf(1, "  wc         Count lines, words, and bytes\n");
  printf(1, "  stressfs   Run a filesystem stress test\n");
  printf(1, "  usertests  Run user-level tests\n");
  printf(1, "  zombie     Run the zombie-process test\n");
  printf(1, "  cd <dir>   Change the current directory\n");
  printf(1, "  exit       Return to the S-OS menu\n\n");
  exit();
}
