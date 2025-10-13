#include "kernel/types.h"
#include "user/user.h"
#include "kernel/param.h"
#define MAXLEN 64

int
main(int argc, char *argv[])
{
  if (argc < 2) {
    fprintf(2, "Usage: xargs <command> ...\n");
    exit(1);
  }


  char *prama[MAXARG];
  int user_argc = 0;

  for (int i = 1; i < argc; i++) {
    prama[user_argc++] = argv[i];
  }

  while (1) {
    char buffer[MAXARG][MAXLEN];
    memset(buffer, 0, MAXARG * MAXLEN);
    int cnt = 0;
    int pos = 0;
    char c;
    int bytes_res;
    while ((bytes_res = read(0, &c, 1)) > 0 && c != '\n') {
        if (c != ' ') {
            buffer[cnt][pos++] = c;
        }
        else {
            cnt++;
            pos = 0;
        }
    }
    if (bytes_res <= 0) {
        break;
    }

    if (pos > 0) {
        cnt++;
    }
    int current_argc = user_argc;
    for (int i = 0; i < cnt && current_argc < MAXARG - 1; i++) {
        prama[current_argc++] = buffer[i];
    }
    prama[current_argc] = 0;
    if (fork() == 0) {
        exec(prama[0], prama);
        exit(0);
    }
    else {
        wait(0);
    }
  }
  exit(0);
}
