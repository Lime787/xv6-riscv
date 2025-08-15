#include <kernel/types.h>
#include <kernel/stat.h>
#include <user/user.h>

int main(int argc, char *argv[])
{
  int mask;

  if (argc < 3)
  {
    fprintf(2, "trace: fewer commands than expected\n");
    exit(1);
  }

  mask = atoi(argv[1]);
  trace(mask);

  // exec() replaces the current process with the new one
  exec(argv[2], &argv[2]);
  fprintf(2, "trace: exec %s failed\n", argv[2]);
  exit(1);
}