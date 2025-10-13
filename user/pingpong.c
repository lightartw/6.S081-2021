#include "kernel/types.h"
#include "kernel/stat.h"
#include "user/user.h"

int
main(int argc, char *argv[])
{
  if(argc != 1){
    fprintf(2, "Usage: pingpong\n");
    exit(1);
  }

  char buf[2];
  int p[2];
  pipe(p);
  if (fork() == 0) {
    // child
    if (read(p[0], buf, 1) <= 0) {
      fprintf(2, "read error\n");
      exit(1);
    }
    printf("%d: received ping\n", getpid());
    close(p[0]);

    if (write(p[1], "a", 1) != 1) {
        fprintf(2, "write error\n");
        exit(1);
    }
    close(p[1]);
    exit(0);
  } else {
    // parent
    if (write(p[1], "b", 1) != 1) {
        fprintf(2, "write error\n");
        exit(1);
    }
    close(p[1]);

    wait(0);

    if (read(p[0], buf, 1) <= 0) {
      fprintf(2, "read error\n");
      exit(1);
    }
    printf("%d: received pong\n", getpid());
    close(p[0]);
    exit(0);
  }
}