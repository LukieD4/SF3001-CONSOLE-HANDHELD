/* A slow or full card for recordings: CARD_MS = delay per write, CARD_STALL = one long stall in ms after 1 MB, CARD_FULL = bytes until "no space" */
#define _GNU_SOURCE
#include <dlfcn.h>
#include <errno.h>
#include <stdlib.h>
#include <string.h>
#include <stdio.h>
#include <unistd.h>
static long total; static int stalled;
ssize_t write(int fd, const void *b, size_t n){
  static ssize_t (*r)(int, const void*, size_t); if (!r) r = dlsym(RTLD_NEXT, "write");
  char l[64], p[256]; snprintf(l, sizeof l, "/proc/self/fd/%d", fd); ssize_t k = readlink(l, p, 255); if (k < 4) return r(fd, b, n); p[k] = 0;
  if (!strstr(p, ".avi")) return r(fd, b, n);
  if (getenv("CARD_MS")) usleep(atoi(getenv("CARD_MS")) * 1000);
  if (getenv("CARD_STALL") && !stalled && total > 1000000) { stalled = 1; usleep(atoi(getenv("CARD_STALL")) * 1000); }
  if (getenv("CARD_FULL") && total + (long)n > atol(getenv("CARD_FULL"))) { errno = ENOSPC; return -1; }
  if (n > 50000) n = 50000;   /* partial writes happen */
  total += n; return r(fd, b, n); }
