/* Pretend SF3000 hardware for testing under qemu: screen, sound device, buttons.
 * FAKE_SCRIPT is a list of frame:action, separated by +:
 *   N:v     film: save every page from here on
 *   N:shot  save the visible page    N:kHEX  set the button word    N:quit  send SIGTERM */
#define _GNU_SOURCE
#include <time.h>
#include <dlfcn.h>
#include <errno.h>
#include <fcntl.h>
#include <linux/fb.h>
#include <pthread.h>
#include <signal.h>
#include <stdarg.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/ioctl.h>
#include <sys/ipc.h>
#include <sys/shm.h>
#include <unistd.h>
#define FBSIZE 0xe11000            /* same size as the console's own device tree gives */
static int stand = -1, lamp = -1;
static char chip[64];      /* devices of the video chip: say yes to everything, and tell what was asked */
static int dark = 1;   /* the stock menu leaves the picture layer switched off */
static int fb = -1, aud = -1, snd = -1, dis = -1, frames;
static struct fb_var_screeninfo var = { .xres = 720, .yres = 1280, .xres_virtual = 720, .yres_virtual = 5120, .bits_per_pixel = 32 };
static volatile uint32_t *keys;
static int (*r_open)(const char*, int, ...);
static int (*r_ioctl)(int, unsigned long, ...);
__attribute__((constructor)) static void setup(void) {
   r_open = dlsym(RTLD_NEXT, "open64"); r_ioctl = dlsym(RTLD_NEXT, "ioctl");
   close(r_open("/tmp/joy_key", O_CREAT | O_RDWR, 0666));
   int id = shmget(ftok("/tmp/joy_key", 'a'), 4, IPC_CREAT | 0666);
   keys = shmat(id, NULL, 0); if (keys == (void*)-1) { perror("shm"); keys = NULL; } else *keys = 0;
}
/* The sound device, as read from the console's own kernel and sound processor: a ring in which every write AND every read is rounded up to
 * 32 bytes and never split over the end. The player reads a 16-byte header, then as many bytes as the header says. What it plays goes to /tmp/heard.raw */
#define RING (640 * 1024)
#define UP(n) (((n) + 31) & ~31u)
static struct { uint8_t m[RING]; unsigned wr, rd; int f, full, lost; uint32_t want; double end; } dev;
static double tnow(void) { struct timespec t; clock_gettime(CLOCK_MONOTONIC, &t); return t.tv_sec + t.tv_nsec / 1e9; }
static uint8_t *dev_take(unsigned n) {
   unsigned r = UP(n), tail = RING - dev.rd, have; uint8_t *p;
   have = dev.wr < dev.rd ? tail > dev.wr ? tail : dev.wr : dev.wr - dev.rd;
   if (!n || have < r) return NULL;
   if (dev.rd + r > RING) { p = dev.m; dev.rd = r; } else { p = dev.m + dev.rd; dev.rd += r; if (dev.rd == RING) dev.rd = 0; }
   return p;
}
static void dev_play(void) {
   double now = tnow(); uint8_t *p; int (*r_openp)(const char*, int, ...) = r_open; static ssize_t (*r_write)(int, const void *, size_t);
   if (!r_write) r_write = dlsym(RTLD_NEXT, "write"); if (!dev.f) dev.f = r_openp("/tmp/heard.raw", O_RDWR | O_CREAT | O_APPEND, 0666);
   while (dev.end - now < .1) {      /* it keeps a tenth of a second ready */
      if (!dev.want) { uint32_t h[4]; if (!(p = dev_take(16))) break; memcpy(h, p, 16); dev.want = h[2] & 0x3fffffff; if (h[0] != 0xffffffff && dev.lost++ < 5) fprintf(stderr, "[fake] SOUND LOST STEP: header %08x, size %u\n", h[0], h[2]); if (!dev.want) continue; }
      if (!(p = dev_take(dev.want))) break;
      if (dev.end && dev.end < now) { static uint8_t z[4800]; int k = (now - dev.end) * 192000 / 4800; while (k-- > 0) if (r_write(dev.f, z, sizeof(z))) {} }
      if (dev.end < now) dev.end = now;
      dev.end += dev.want / 192000.; if (r_write(dev.f, p, dev.want)) {} dev.want = 0;
   }
}
static int dev_put(const void *d, unsigned n) {
   unsigned r = UP(n), at;
   dev_play();
   if (dev.wr >= dev.rd) { unsigned tail = RING - dev.wr; if (r < tail || (r == tail && dev.rd)) at = dev.wr; else if (r < dev.rd) at = 0; else return -1; }
   else if (r < dev.rd - dev.wr) at = dev.wr; else return -1;
   memcpy(dev.m + at, d, n); dev.wr = at + r == RING ? 0 : at + r; dev_play(); return n;
}
ssize_t write(int fd, const void *d, size_t n) {
   static ssize_t (*r_write)(int, const void *, size_t); static int count;
   if (!r_write) r_write = dlsym(RTLD_NEXT, "write");
   if (fd >= 0 && fd == lamp) fprintf(stderr, "[fake] backlight %d\n", *(const int*)d);
   if (fd < 0 || fd != aud) return r_write(fd, d, n);
   if (getenv("FAKE_AUD_FAIL") && *getenv("FAKE_AUD_FAIL") && ++count >= 200 && count < 330) { errno = EPERM; return -1; }   /* refuses everything for a while */
   if (dev_put(d, n) < 0) { if (!dev.full++) fprintf(stderr, "[fake] sound buffer full\n"); errno = EPERM; return -1; }
   return r_write(fd, d, n);
}
int close(int fd) {   /* forget closed devices, their numbers get reused */
   static int (*r_close)(int); if (!r_close) r_close = dlsym(RTLD_NEXT, "close");
   if (fd >= 0 && fd < 64) chip[fd] = 0; if (fd == dis) dis = -1; if (fd == lamp) lamp = -1; if (fd == stand) stand = -1; if (fd == snd) snd = -1; if (fd == aud) aud = -1; if (fd == fb) fb = -1;
   return r_close(fd);
}
static const char *script; static char part[4000];
static void pick(void) {   /* FAKE_SCRIPTS = one script per program that opens the screen, separated by / */
   const char *s = getenv("FAKE_SCRIPTS"); int n = 0, i, f; char c = 0;
   if (script) return;
   script = getenv("FAKE_SCRIPT"); if (!s || !*s) return;
   if ((f = r_open("/tmp/fake_n", O_RDWR | O_CREAT, 0666)) >= 0) { if (read(f, &c, 1) == 1) n = c; c = n + 1; pwrite(f, &c, 1, 0); close(f); }
   for (i = 0; i < n && s; i++) if ((s = strchr(s, '/'))) s++;
   snprintf(part, sizeof(part), "%s", s ? s : ""); if ((s = strchr(part, '/'))) part[s - part] = 0; script = part;
   if (getenv("FAKE_NAME")) { static char name[40]; snprintf(name, sizeof(name), "%s%d", getenv("FAKE_NAME"), n + 1); setenv("FAKE_NAME", name, 1); }
}
static void tell_var(void) { int f = r_open("/tmp/fb.var", O_CREAT | O_WRONLY, 0666); if (pwrite(f, &var, sizeof(var), 0)) {} close(f); }      /* for a second program that looks at the screen */
static int fake_open(const char *p, int fl, int mode) {
   if (!strcmp(p, "/dev/fb0")) { pick(); { int f = r_open("/tmp/fb.var", O_RDONLY); struct fb_var_screeninfo v; if (f >= 0) { if (read(f, &v, sizeof(v)) == sizeof(v) && v.xres) var = v; close(f); } }      /* as the program before left it */ fb = r_open("/tmp/fb.raw", O_RDWR | O_CREAT, 0666); if (ftruncate(fb, FBSIZE)) {} return fb; }
   if (!getenv("FAKE_CHIP") && !strcmp(p, "/dev/auddec")) dev.wr = dev.rd = dev.want = dev.full = 0;
   if (!getenv("FAKE_CHIP") && !strcmp(p, "/dev/auddec")) return aud = r_open("/tmp/auddec.raw", O_RDWR | O_CREAT | O_TRUNC, 0666);
   if (!getenv("FAKE_CHIP") && !strcmp(p, "/dev/sndC0i2so")) return snd = r_open("/dev/null", O_RDWR);
   if (!strcmp(p, "/dev/backlight")) { int v = 153, f = r_open("/tmp/light", O_RDWR | O_CREAT | O_EXCL, 0666); if (f >= 0) { if (pwrite(f, &v, 4, 0)) {} close(f); } return lamp = r_open("/tmp/light", O_RDWR, 0); }
   if (!strcmp(p, "/dev/standby")) return stand = r_open("/dev/null", O_RDWR);
   if ((getenv("FAKE_CHIP") || !strcmp(p, "/dev/mmz")) && !strncmp(p, "/dev/", 5) && strcmp(p, "/dev/null") && strcmp(p, "/dev/dis") && strcmp(p, "/dev/fb0")) { int f = strstr(p, "mmz") ? r_open("/tmp/mmz.raw", O_RDWR | O_CREAT, 0666) : r_open("/dev/null", O_RDWR); if (strstr(p, "mmz") && ftruncate(f, 64 << 20)) {} fprintf(stderr, "[chip] open %s = %d\n", p, f); if (f >= 0 && f < 64) chip[f] = 1; return f; }
   if (!strcmp(p, "/dev/mem") && getenv("FAKE_MEM")) { int f = r_open("/tmp/fb2.raw", O_RDWR | O_CREAT, 0666); if (ftruncate(f, FBSIZE + 65536)) {} return f; }      /* a second view of the screen memory that knows nothing yet */
   if (!strcmp(p, "/dev/dis")) return dis = r_open("/dev/null", O_RDWR);
   return r_open(p, fl, mode);
}
int open(const char *p, int fl, ...)   { va_list a; va_start(a, fl); int m = va_arg(a, int); va_end(a); return fake_open(p, fl, m); }
int open64(const char *p, int fl, ...) { va_list a; va_start(a, fl); int m = va_arg(a, int); va_end(a); return fake_open(p, fl, m); }
static uint16_t sc[4] = { 1, 1, 1, 1 };
static void shot(int n) {   /* what the 480x854 panel shows: the visible page, enlarged */
   static uint32_t deep[480 * 854]; static uint16_t page[480 * 854], out[480 * 854]; char name[64]; unsigned w = var.xres, h = var.yres;
   if (w * h > 480 * 854) return;
   if (dark) fprintf(stderr, "[fake] shot %d: THE SCREEN IS SWITCHED OFF\n", n);
   if (var.bits_per_pixel == 32) { pread(fb, deep, w * h * 4, (off_t)var.yoffset * w * 4); for (unsigned i = 0; i < w * h; i++) { uint32_t v = deep[i]; if (getenv("FAKE_FILM")) { unsigned s = v >> 24, k = (i / w / 40 + i % w / 40) & 1 ? 150 : 90, r = (v >> 16 & 255) * s / 255 + k * (255 - s) / 255, g = (v >> 8 & 255) * s / 255 + k * (255 - s) / 255, b = (v & 255) * s / 255 + 60 * (255 - s) / 255; page[i] = r >> 3 << 11 | g >> 2 << 5 | b >> 3; } else page[i] = v >> 24 != 255 && v ? 0xF81F : (v >> 8 & 0xF800) | (v >> 5 & 0x7E0) | (v >> 3 & 31); } }
   else pread(fb, page, w * h * 2, (off_t)var.yoffset * w * 2);
   for (unsigned y = 0; y < 854; y++) for (unsigned x = 0; x < 480; x++) { unsigned sx = x * sc[0] / sc[2], sy = y * sc[1] / sc[3]; out[y * 480 + x] = sx < w && sy < h ? page[sy * w + sx] : 0xF81F; }
   if (dark) memset(out, 0, sizeof(out));
   snprintf(name, sizeof(name), "/out/shot_%s_%d.raw", getenv("FAKE_NAME"), n);
   int f = r_open(name, O_CREAT | O_TRUNC | O_WRONLY, 0666); if (write(f, out, sizeof(out))) {} close(f);
}
static int film = -1;
static int by_time;      /* FAKE_STEP=ms: the script goes by time, also while the program draws nothing */
static void go_on(void) {
   const char *s = script; frames++;
   while (s && *s) {
      char *e; long n = strtol(s, &e, 10);
      if (n == frames && *e == ':') {
         if (e[1] == 's') shot(frames);
         else if (e[1] == 'p') { static uint16_t all[3 * 480 * 854]; char nm[64]; int f; snprintf(nm, sizeof(nm), "/out/pages_%d_%u.raw", frames, var.yoffset / 854); if (pread(fb, all, sizeof(all), 0) && (f = r_open(nm, O_CREAT | O_TRUNC | O_WRONLY, 0666)) >= 0) { if (write(f, all, sizeof(all))) {} close(f); } }      /* all three pages; the name ends with the one on show */
         else if (e[1] == 'k' && keys) *keys = strtoul(e + 2, NULL, 16);
         else if (e[1] == 'x') kill(getpid(), SIGKILL);   /* power off */
         else if (e[1] == 'v') film = r_open("/out/film.raw", O_CREAT | O_TRUNC | O_WRONLY, 0666);   /* keep every page from here */
         else if (e[1] == 'q') { fprintf(stderr, "[fake] %d frames, asking to quit\n", frames); kill(getpid(), SIGTERM); }
      }
      s = strchr(s, '+'); if (s) s++;
   }
}
static void *ticker(void *x) { (void)x; while (!script || fb < 0) usleep(5000); for (;;) { usleep(by_time * 1000); go_on(); } return NULL; }
/* FAKE_WATCH=1: every picture of the menu is looked at: white points where the big title stands, and where its note stands */
static void watch(void) {
   static uint16_t p[480 * 854]; static int n, seen; int x, y, title = 0, note = 0, icon = 0; n++;
   if (var.bits_per_pixel != 16 || var.xres != 480) return; if (pread(fb, p, sizeof(p), (off_t)var.yoffset * 960) != sizeof(p)) return;
   for (x = 250; x < 700; x++) { for (y = 246; y < 282; y++) { uint16_t v = p[x * 480 + 479 - y]; if ((v >> 11) > 24 && (v & 31) > 24) title++; } for (y = 285; y < 299; y++) { uint16_t v = p[x * 480 + 479 - y]; if ((v >> 11) > 20 && (v & 31) > 16) note++; } }
   for (x = 196; x < 234; x++) for (y = 256; y < 292; y++) { uint16_t v = p[x * 480 + 479 - y]; if ((v >> 11) > 29 && (v & 31) > 29) icon++; } if (icon < 20) return;      /* a line on its way, not one at rest */
   { static uint16_t had[480 * 854]; static int shots; if (n > 20 && note > 25 && title < 5 && shots < 6) { char nm[64]; int f; snprintf(nm, sizeof(nm), "/out/shot_watch_%d.raw", n * 10 + 1); f = r_open(nm, O_CREAT | O_TRUNC | O_WRONLY, 0666); if (write(f, p, sizeof(p))) {} close(f); snprintf(nm, sizeof(nm), "/out/shot_watch_%d.raw", n * 10); f = r_open(nm, O_CREAT | O_TRUNC | O_WRONLY, 0666); if (write(f, had, sizeof(had))) {} close(f); shots++; } memcpy(had, p, sizeof(p)); }
   if (title > 30) seen++; if (note > 25 && title < 5) fprintf(stderr, "[watch] picture %d: NO TITLE (%d), note %d\n", n, title, note); if (n % 200 == 0) fprintf(stderr, "[watch] %d pictures, %d with a title\n", n, seen);
}
static void pan(void) {
   if (getenv("FAKE_WATCH")) watch();
   if (!by_time) { if (getenv("FAKE_STEP")) { pthread_t t; by_time = atoi(getenv("FAKE_STEP")); pthread_create(&t, NULL, ticker, NULL); } else go_on(); }
   if (film >= 0 && var.bits_per_pixel == 16 && var.xres == 480) { static uint16_t p[480 * 854]; pread(fb, p, sizeof(p), (off_t)var.yoffset * 960); if (dark) memset(p, 0, sizeof(p)); if (write(film, p, sizeof(p))) {} }
}
int ioctl(int fd, unsigned long req, ...) {
   va_list a; va_start(a, req); void *p = va_arg(a, void*); va_end(a); uint32_t r = req;
   if (fd >= 0 && fd == fb) switch (r) {
      case FBIOGET_VSCREENINFO: memcpy(p, &var, sizeof(var)); return 0;
      case FBIOPUT_VSCREENINFO: { struct fb_var_screeninfo *v = p;
         if ((uint64_t)v->xres_virtual * v->yres_virtual * v->bits_per_pixel / 8 > FBSIZE) { errno = EINVAL; return -1; }
         var = *v; tell_var(); fprintf(stderr, "[fake] mode %ux%u virt %u bpp %u\n", v->xres, v->yres, v->yres_virtual, v->bits_per_pixel); return 0; }
      case FBIOGET_FSCREENINFO: { struct fb_fix_screeninfo *f = p; memset(f, 0, sizeof(*f)); f->smem_len = FBSIZE; f->smem_start = 65536; f->line_length = var.xres_virtual * var.bits_per_pixel / 8; return 0; }
      case FBIOBLANK: dark = p != NULL; if (dark && getenv("FAKE_WAKE") && keys && !fork()) { usleep(1500000); *keys = 0x2000; usleep(400000); *keys = 0; _exit(0); } return 0;   /* somebody presses a button later */
      case FBIOPAN_DISPLAY: var.yoffset = ((struct fb_var_screeninfo*)p)->yoffset; tell_var(); pan(); return 0;
      case 0x80044620u: { struct timespec t; clock_gettime(CLOCK_MONOTONIC, &t); usleep(16667 - (t.tv_sec % 1000 * 1000000LL + t.tv_nsec / 1000) % 16667); return 0; } /* next 60 Hz tick */
      case 0x80080d00u: { uint16_t *q = p; memcpy(sc, q, 8); fprintf(stderr, "[fake] scale %u x %u -> %u x %u\n", q[0], q[1], q[2], q[3]); return 0; }
      default: return 0;
   }
   if (fd >= 0 && fd == stand) { fprintf(stderr, "[fake] standby ioctl %x, arg %p, screen %s\n", r, p, dark ? "off" : "ON"); const char *how = getenv("FAKE_STANDBY"); if (how && *how == 'r') { errno = EPERM; return -1; } if (how && *how == 'e') _exit(99); if (r == 0x20002703u) { fflush(stderr); int f = r_open("/tmp/test_done", O_CREAT | O_WRONLY, 0666); close(f); for (;;) pause(); } return 0; }
   if (fd >= 0 && fd == dis) { ((uint16_t*)p)[4] = 480; ((uint16_t*)p)[5] = 854; return 0; }
   if (fd >= 0 && fd == aud) { if (r == 0x82780301u) fprintf(stderr, "[fake] sound bits %u ch %u rate %u\n", ((uint8_t*)p)[2], ((uint8_t*)p)[3], ((uint32_t*)p)[3]); return 0; }
   if (fd >= 0 && fd == snd) { if (r == 0x4001080cu) *(uint8_t*)p = 42; if (r == 0x8001080bu) fprintf(stderr, "[fake] volume set to %u\n", *(uint8_t*)p); return 0; }
   if (fd >= 0 && fd < 64 && chip[fd]) { if (r == 0xc0101901 && p) { static uint32_t top; uint32_t *q = p; q[3] = top; top += (q[2] + 0x1fff) & ~0xfffu; } static int n; unsigned i, l = r >> 16 & 0x1fff; if (n++ < 60) { fprintf(stderr, "[chip] %d: %08x", fd, r); if (r & 0x80000000u && (uintptr_t)p > 4096) for (i = 0; i < l / 4; i++) if (((uint32_t *)p)[i]) fprintf(stderr, " %u=%x", i, ((uint32_t *)p)[i]); else fprintf(stderr, " %p", p); fprintf(stderr, "\n"); } if (r & 0x40000000u && !(r & 0x80000000u) && l < 4096 && (uintptr_t)p > 4096) memset(p, 0, l); return 0; }
   return r_ioctl(fd, req, p);
}

/* a clock of its own, so that the menu can set it without touching the PC's */
#include <sys/time.h>
static long clock_off; static int clock_begun;
time_t time(time_t *t) { struct timespec c; long v; if (!clock_begun) { clock_begun = 1; clock_off = getenv("FAKE_TIME") ? atol(getenv("FAKE_TIME")) - (long)tnow() : 0; } if (getenv("FAKE_TIME") || clock_off) v = clock_off + (long)tnow(); else { clock_gettime(CLOCK_REALTIME, &c); v = c.tv_sec; } if (t) *t = v; return v; }
int settimeofday(const struct timeval *v, const struct timezone *z) { (void)z; time(NULL); clock_off = v->tv_sec - (long)tnow(); fprintf(stderr, "[fake] clock set to %ld\n", (long)v->tv_sec); return 0; }

/* a program that starts itself again: through the emulator, without this library */
int execl(const char *path, const char *a0, ...)
{
   char *v[24] = { "/qemu", "-cpu", "74Kf", "-E", "LD_LIBRARY_PATH=/lib" }; int n = 5; const char *a; va_list l; (void)a0;
   if (strcmp(path, "/proc/self/exe") == 0) { errno = ENOENT; return -1; }
   v[n++] = (char *)path; va_start(l, a0); while (n < 23 && (a = va_arg(l, const char *))) v[n++] = (char *)a; va_end(l); v[n] = NULL;
   { char *none[] = { NULL }; return execve("/qemu", v, none); }
}
