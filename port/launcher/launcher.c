/* libemu_vrt.so : starts RetroArch from the SF3000 stock menu (rkgame v1.50) without replacing any stock file.
 * rkgame's built-in table opens .vt3 files with libemu_vrt.so, which the stock firmware does not have. It asks
 * retro_is_support() first, so that one function is enough. This process then becomes start.sh. */
#define _GNU_SOURCE
#include <dlfcn.h>
#include <fcntl.h>
#include <signal.h>
#include <stdio.h>
#include <string.h>
#include <sys/ipc.h>
#include <sys/shm.h>
#include <unistd.h>

#define START "/mnt/sdcard/retroarch/start.sh"
#define BOOT  "/mnt/sdcard/retroarch/boot/retroarch.vt3"

static int select_held(void)
{
   key_t k = ftok("/tmp/joy_key", 'a'); int id = k == -1 ? -1 : shmget(k, 0, 0), held; unsigned *p;
   if (id < 0 || (p = shmat(id, NULL, SHM_RDONLY)) == (void *)-1) return 0;
   held = *(volatile unsigned *)p & 1; shmdt(p); return held;
}

/* icube starts a second menu when this one goes quiet, so it has to be paused */
static pid_t pause_icube(void)
{
   char f[40], n[16] = ""; pid_t p = getppid(); FILE *h;
   snprintf(f, sizeof(f), "/proc/%d/comm", (int)p);
   if (!(h = fopen(f, "r"))) return 0;
   if (!fgets(n, sizeof(n), h)) n[0] = 0;
   fclose(h);
   if (strcmp(n, "icube\n")) return 0;
   kill(p, SIGSTOP); return p;
}

int retro_is_support(const char *path)
{
   void (*menu)(void); sigset_t none; pid_t icube; int i;
   if (!path || strcmp(path, BOOT)) return -1;
   if (access("/tmp/ra_back", F_OK)) {      /* absent: RetroArch has not handed back since power-on */
      const char *mode = select_held() ? "stock" : "run";
      icube = pause_icube();
      for (i = 3; i < 1024; i++) fcntl(i, F_SETFD, FD_CLOEXEC);   /* let go of screen, sound and buttons */
      for (i = 1; i < 32; i++) signal(i, SIG_DFL);
      sigemptyset(&none); sigprocmask(SIG_SETMASK, &none, NULL);
      execl("/bin/sh", "sh", START, mode, (char *)NULL);
      if (icube) kill(icube, SIGCONT);
   }
   /* Autorun is still on although start.sh should have hidden it, or it could not start: show the menu from here. */
   menu = (void (*)(void))dlsym(RTLD_DEFAULT, "main_menu");
   if (menu) { menu(); _exit(0); }
   return -1;
}
