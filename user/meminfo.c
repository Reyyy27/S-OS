#include "types.h"
#include "user.h"

int
main(void)
{
  int total_pages, free_pages;

  if(meminfo(&total_pages, &free_pages) < 0){
    printf(2, "meminfo: unable to read memory statistics\n");
    exit();
  }

  printf(1, "\nPhysical memory statistics:\n");
  printf(1, "  Total:     %d KB\n", total_pages * 4);
  printf(1, "  Used:      %d KB\n", (total_pages - free_pages) * 4);
  printf(1, "  Available: %d KB\n\n", free_pages * 4);
  exit();
}
