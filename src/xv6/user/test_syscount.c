#include "kernel/types.h"
#include "kernel/stat.h"
#include "user/user.h"

int
main(void)
{
  int s1 = getsyscount();
  int pid = getpid();
  int up = uptime();
  int s2 = getsyscount();

  printf("[Member 3] pid=%d uptime=%d | syscount before=%d after=%d (delta=%d)\n",
         pid, up, s1, s2, s2 - s1);
  exit(0);
}
