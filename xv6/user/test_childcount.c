#include "kernel/types.h"
#include "kernel/stat.h"
#include "user/user.h"

int
main(void)
{
  printf("[Member 1] Initial getchildcount() = %d\n", getchildcount());

  for (int i = 0; i < 3; i++) {
    int pid = fork();
    if (pid == 0) {
      // Child process exits immediately
      exit(0);
    }
    wait(0);
    printf("[Member 1] After fork #%d, getchildcount() = %d\n",
           i + 1, getchildcount());
  }

  exit(0);
}
