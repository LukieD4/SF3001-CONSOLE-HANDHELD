/* Stands in for the console: battery and charger readings, buttons, screen layer and the drawing library.
 * SCRIPT="ms:battery:charger[:lowgpio],..." . The main loop's 20 ms sleep is shortened (SLEEP us), the clock is real. */
#define _GNU_SOURCE
#include <dlfcn.h>
#include <fcntl.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/mman.h>
#include <sys/shm.h>
#include <time.h>
#include <unistd.h>
#include <sys/stat.h>
int g_switch[6];
#ifdef REAL
void see(long);
#endif
static double slope, slope_from; static long slope_at; static int low2 = -1;   /* a second button held at the same time */
static int fdkind[64]; static unsigned gpio[8224/4]; static int bat, chg, low = -1, layer = -1, loops; static long t0;
__attribute__((constructor)) static void first(void){ long t; sscanf(getenv("SCRIPT"), "%ld:%d:%d", &t, &bat, &chg); }
#include <sys/syscall.h>
/* time since the start of the test, RATE times as fast */
int clock_gettime(clockid_t c, struct timespec *t){ if (syscall(SYS_clock_gettime, c, t)) return -1; if (c == CLOCK_REALTIME) return 0; static long long b; static int rate; long long v = t->tv_sec*1000000000LL + t->tv_nsec;
  if (!b) { b = v - 1000000; rate = getenv("RATE") ? atoi(getenv("RATE")) : 1; } v = (v - b)*rate; t->tv_sec = v/1000000000; t->tv_nsec = v%1000000000; return 0; }
static long ms(void){ struct timespec t; clock_gettime(CLOCK_MONOTONIC, &t); long v = t.tv_sec*1000L + t.tv_nsec/1000000; if (!t0) t0 = v; return v - t0; }
static void say(const char *f, ...);
int reboot(int how){ say("RESTART %x", how); return 0; }
/* ORDERS="ms:line;ms:line": lines for /tmp/osd, or "card 0", "card 1", "ls" */
static void orders(void){ static char *s; static int begun; if (!begun) { begun = 1; s = getenv("ORDERS"); }
  while (s && *s && ms() >= atol(s)) { char l[256]; char *b = strchr(s, ':') + 1, *e = strchr(b, ';'); int n = e ? e - b : (int)strlen(b); snprintf(l, sizeof l, "%.*s\n", n, b); say("order %.*s", n, b);
    if (!strncmp(l, "card", 4)) { if (l[5] == '2') { unlink(getenv("CARDNO")); rmdir("/sys/block/mmcblk0"); mkdir("/sys/block/mmcblk1", 0777); } else if (l[5] == '0') { if (getenv("CARDNO")) unlink(getenv("CARDNO")); rmdir("/sys/block/mmcblk0"); } else mkdir("/sys/block/mmcblk0", 0777); } else { int fd = syscall(SYS_open, "/tmp/osd", O_WRONLY | O_NONBLOCK); if (fd < 0) say("no pipe"); else { write(fd, l, strlen(l)); syscall(SYS_close, fd); } }
    s = e ? e + 1 : 0; } }
static void say(const char *f, ...){ va_list a; va_start(a, f); fprintf(stderr, "@%ld ", ms()); vfprintf(stderr, f, a); fputc('\n', stderr); va_end(a); }
int open(const char *p, int fl, ...){
  static int (*r)(const char*, int, ...); if (!r) r = dlsym(RTLD_NEXT, "open");
  int k = !strcmp(p,"/dev/check_adc1") ? 1 : !strcmp(p,"/dev/check_adc2") ? 2 : !strcmp(p,"/dev/mem") ? 3 : !strcmp(p,"/dev/fb1") ? 4 : !strncmp(p,"/dev/",5) ? 5 : 0;
  if (!k) return r(p, fl, 0666);
  if (!strcmp(p, "/dev/backlight")) { static int once; int fd = r("/tmp/backlight", O_RDWR | O_CREAT, 0666); if (!once++) { int v = 153; write(fd, &v, 4); lseek(fd, 0, SEEK_SET); } return fd; }   /* holds one number, as the real one */
  if (k == 5) { if (getenv("TRACE")) say("open %s", p); if (strstr(p, "persistentmem")) return -1; }
  if (!strcmp(p, "/dev/fb0") && !access("/tmp/fb.raw", F_OK)) { int fd = r("/tmp/fb.raw", O_RDWR); if (fd >= 0 && fd < 64) fdkind[fd] = 9; return fd; }
  int fd = r("/dev/null", O_RDWR); if (fd >= 0 && fd < 64) fdkind[fd] = k; return fd; }
int close(int fd){ static int (*r)(int); if (!r) r = dlsym(RTLD_NEXT, "close"); if (fd >= 0 && fd < 64) fdkind[fd] = 0; return r(fd); }
ssize_t read(int fd, void *b, size_t n){ static ssize_t (*r)(int, void*, size_t); if (!r) r = dlsym(RTLD_NEXT, "read");
  if (fd >= 0 && fd < 64 && (fdkind[fd] == 1 || fdkind[fd] == 2)) { *(unsigned char*)b = fdkind[fd] == 1 ? bat : chg; return 1; } return r(fd, b, n); }
int ioctl(int fd, unsigned long q, ...){ va_list a; va_start(a, q); long v = va_arg(a, long); va_end(a);
  if (fd >= 0 && fd < 64 && fdkind[fd] == 9) { if (q == 0x4600) { int f = syscall(SYS_open, "/tmp/fb.var", O_RDONLY); if (f < 0) return -1; syscall(SYS_read, f, (void *)v, 160); syscall(SYS_close, f); return 0; } if (q == 0x4602) { memset((void *)v, 0, 64); ((unsigned *)v)[5] = 0xe11000; return 0; } }
  if (getenv("VALUES") && fd >= 0 && fd < 64 && fdkind[fd] == 5) fprintf(stderr, "value %lx %d\n", q, v > 0x10000 ? *(unsigned char*)v : (int)v);
  if (fd >= 0 && fd < 64 && fdkind[fd] == 4 && q == 0x4611 && layer != !v) { layer = !v; say("layer %s", v ? "off" : "on"); } return 0; }
void *mmap(void *a, size_t n, int p, int f, int fd, off_t o){ static void *(*r)(void*, size_t, int, int, int, off_t); if (!r) r = dlsym(RTLD_NEXT, "mmap");
  if (fd >= 0 && fd < 64 && fdkind[fd] == 3) { memset(gpio, 0xff, sizeof gpio); return gpio; } return r(a, n, p, f, fd, o); }
int munmap(void *a, size_t n){ static int (*r)(void*, size_t); if (!r) r = dlsym(RTLD_NEXT, "munmap"); return a == (void*)gpio ? 0 : r(a, n); }
int usleep(useconds_t u){ static int (*r)(useconds_t); if (!r) r = dlsym(RTLD_NEXT, "usleep");
  if (u != 20000) return r(u);
  static char *s; static long next = -1; static int begun; if (!begun) { begun = 1; s = getenv("SCRIPT"); next = atol(s); }
  loops++; orders();
  { static int seen = -1; int v = -1, f = syscall(SYS_open, "/tmp/backlight", O_RDONLY); if (f >= 0) { syscall(SYS_read, f, &v, 4); syscall(SYS_close, f); } if (getenv("LIGHT") && v != seen) say("light %d", seen = v); }
  { static char h[128]; char b[128] = ""; int f = syscall(SYS_open, "/tmp/osd.state", O_RDONLY); if (f >= 0) { syscall(SYS_read, f, b, 127); syscall(SYS_close, f); } if (getenv("STATE") && strcmp(b, h)) { strcpy(h, b); say("state %.*s", (int)strcspn(b, "\n"), b); } }
  while (next >= 0 && ms() >= next) { long t; int g = -1; low2 = -1; slope = 0; bat = chg = 0; sscanf(s, "%ld:%d:%d:%d:%d", &t, &bat, &chg, &g, &low2);
    if (low >= 0) for (int i = 0; i < 4; i++) ((unsigned*)((char*)gpio + (int[]){0x44,0xc4,0xe4,0x344}[i]))[3] = ~0u;
    { char *d = strchr(s, '/'), *c = strchr(s, ','); if (d && (!c || d < c)) { slope = atof(d + 1); slope_at = ms(); slope_from = bat; } }   /* "/N": raw steps lost per minute */
    low = g; say("== battery %d charger %d%s", bat*1890/241, chg*1890/241, g >= 0 ? " volume button held" : "");
    s = strchr(s, ','); if (s) next = atol(++s); else next = -1; }
  if (slope != 0) bat = slope_from - slope * (ms() - slope_at) / 60000 + .5;
  if (low >= 0) ((unsigned*)((char*)gpio + (int[]){0x44,0xc4,0xe4,0x344}[low>>5]))[3] &= ~(1u << (low & 31));
  if (low2 >= 0) ((unsigned*)((char*)gpio + (int[]){0x44,0xc4,0xe4,0x344}[low2>>5]))[3] &= ~(1u << (low2 & 31));
#ifdef REAL
  see(ms());
#endif
  if (ms() > atol(getenv("END"))) { int id = shmget(ftok("/tmp/joy_key",'a'), 4, 0666); int *k = id < 0 ? 0 : shmat(id, 0, 0); say("end, %d loops, buttons word %x", loops, k ? *k : -1); _exit(0); }
  return r(getenv("SLEEP") ? atoi(getenv("SLEEP")) : 2000); }
#ifndef REAL
/* drawing library */
typedef struct { int alive, w, h; const void *img; } O; static O obj[4096]; static int no = 1;
static const char *nm(const void *i){ switch ((unsigned)i) { case 0x42e040: return "10% (red)"; case 0x413580: return "25%"; case 0x42c9a0: return "50%"; case 0x408da0: return "75%"; case 0x40a440: return "100%"; case 0x42afc0: return "CHARGING"; case 0x414c20: return "stock low-battery warning"; } return 0; }
int lv_obj_is_valid(O *o){ return o && o->alive; }
O *lv_obj_create(O *p){ if (no >= 4096) { say("OUT OF OBJECTS"); _exit(3);} O *o = &obj[no++]; o->alive = 1; return o; }
void lv_obj_del(O *o){ if (!o || !o->alive) { say("BAD DELETE"); _exit(4); } o->alive = 0; if (o->img && nm(o->img)) say("hide %s", nm(o->img)); }
void lv_obj_set_style_bg_img_src(O *o, const void *i, int s){ if (o->img != i && nm(i)) say("show %s", nm(i)); if (!nm(i) && getenv("TRACE")) say("image %p", i); o->img = i; }
#define N(f) int f(){ return 0; }
#define P(f) void *f(){ return &obj[0]; }
void *lv_timer_create(){ return obj; }
P(lv_disp_get_default) P(lv_disp_get_scr_act) P(lv_group_create)
N(lv_hc_init_ex) N(lv_anim_del_all) N(lv_group_set_default) N(fbdev_set_rotate_and_resolution_sw) N(lv_refr_now) N(lv_fb_hotplug_support_set)
N(lv_obj_set_style_border_width) N(lv_obj_set_style_border_color) N(lv_timer_reset) N(lv_obj_set_style_bg_opa) N(lv_obj_set_style_radius) N(lv_obj_align) N(lv_anim_init) N(lv_obj_set_size)
N(lv_timer_set_repeat_count) N(custom_tick_get) N(lv_timer_handler) N(lv_anim_path_linear) N(lv_anim_start) N(lv_timer_del) N(lv_indev_set_group) N(lv_anim_del) N(lv_obj_clear_flag)
#endif
