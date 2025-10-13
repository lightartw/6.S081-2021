#include "kernel/types.h"
#include "kernel/stat.h"
#include "user/user.h"

void sieve(int read_fd);

int
main(int argc, char *argv[])
{
  if(argc != 1){
    fprintf(2, "Usage: primes\n");
    exit(1);
  }

  int p[2];
  pipe(p);
  if (fork() == 0) {
      close(p[1]);
      sieve(p[0]);
  } 
  else {
      close(p[0]);
      for (int i = 2; i <= 35; i++) {
          write(p[1], &i, sizeof(i));
      }
      close(p[1]);
      wait(0);
      exit(0);
  }
}

void
sieve(int read_fd)
{
    int prime, num;
    if (read(read_fd, &prime, sizeof(prime)) == 0) {
        close(read_fd);
        exit(0);
    }
    printf("prime %d\n", prime);

    int p2[2];
    pipe(p2);
    
    if (fork() == 0) {
        close(p2[1]);
        close(read_fd);
        sieve(p2[0]);
        exit(0);
    }
    else {
        close(p2[0]);
        while (read(read_fd, &num, sizeof(num)) != 0) {
            if (num % prime != 0) {
                write(p2[1], &num, sizeof(num));
            }
        }

        close(p2[1]);
        close(read_fd);
        wait(0);
        exit(0);
    }
}