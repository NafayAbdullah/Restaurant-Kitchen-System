#include "kernel/types.h"
#include "kernel/stat.h"
#include "user/user.h"

int
main(void)
{
  int t1 = getrunticks();
  printf("[Member 2] Initial getrunticks() = %d\n", t1);

  // Yield CPU across multiple timer ticks using pause()
  for (int i = 0; i < 5; i++) {
    pause(2);
  }

  int t2 = getrunticks();
  printf("[Member 2] After 5 pauses, getrunticks() = %d\n", t2);
  exit(0);
}
