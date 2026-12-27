/* Stand-in for rkgame v1.50's startup, following its disassembly: settings, heartbeat, autorun or main menu. */
#include <dlfcn.h>
#include <pthread.h>
#include <stdio.h>
#include <string.h>
#include <sys/shm.h>
#include <unistd.h>
#include <fcntl.h>
#include <stdlib.h>
#include <sys/ipc.h>
static volatile int *hb;
static void *beat(void *x) { for (;;) { hb[1]++; usleep(20000); } return x; }
static void say(const char *s) { FILE *f = fopen("/out/launch.txt", "a"); fprintf(f, "[menu %d] %s\n", (int)getpid(), s); fclose(f); }
void main_menu(void) { say("STOCK MENU SHOWN"); sleep(12); say("still in the stock menu after 12 s"); FILE *f = fopen("/tmp/test_done", "w"); fclose(f); sleep(60); }
int main(void) { char b[4096] = "", file[256] = ""; FILE *f = fopen("/mnt/sdcard/cubegm/setting.xml", "r"); b[fread(b, 1, 4095, f)] = 0; fclose(f);
   char *a = strstr(b, "<autorun file=\""); if (a) sscanf(a, "<autorun file=\"%255[^\"]", file); open("/dev/null", O_RDONLY);
   { FILE *k = fopen("/tmp/joy_key", "a"); fclose(k); int *j = shmat(shmget(ftok("/tmp/joy_key", 'a'), 4, IPC_CREAT | 0666), NULL, 0); *j = getenv("HOLD") ? atoi(getenv("HOLD")) : 0; }
   hb = shmat(shmget(1234, 452, 950), NULL, 0); hb[0] = 1; hb[1] = 0; pthread_t t; pthread_create(&t, NULL, beat, NULL);
   if (!file[0]) { main_menu(); return 0; }
   say("autorun"); f = fopen(file, "rb"); if (!f) { say("autorun file missing"); return 0; } fclose(f);
   void *h = dlopen("/mnt/sdcard/cubegm/cores/libemu_vrt.so", RTLD_NOW); if (!h) { say(dlerror()); return 0; }
   int (*s)(const char *) = dlsym(h, "retro_is_support"); if (s && s(file) < 0) { say("declined, menu process ends"); return 0; } return 0; }
