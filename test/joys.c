/* LD_PRELOAD beside osd.so: programs that only read the buttons get them from JOYS="ms:hex,ms:hex" */
#define _GNU_SOURCE
#include <dlfcn.h>
#include <pthread.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#include <sys/shm.h>
#include <time.h>
#include <unistd.h>
static uint32_t word;
static void *go(void *x) { char *s = getenv("JOYS"); struct timespec t; long z = -1; (void)x; while (s && *s) { char *e; long at = strtol(s, &e, 10), n; clock_gettime(CLOCK_MONOTONIC, &t); n = t.tv_sec * 1000 + t.tv_nsec / 1000000; if (z < 0) z = n; if (n - z < at) { usleep(5000); continue; } word = strtoul(e + 1, &e, 16); s = *e ? e + 1 : e; } return NULL; }
void *shmat(int id, const void *a, int f) { static void *(*r)(int, const void *, int); if (!r) r = dlsym(RTLD_NEXT, "shmat"); if (f == SHM_RDONLY && getenv("JOYS")) { pthread_t t; static int on; if (!on++) pthread_create(&t, NULL, go, NULL); return &word; } return r(id, a, f); }
