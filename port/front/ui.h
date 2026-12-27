/* ui.h : what the menu and the media program share: screen, sound, drawing, buttons, messages. Our own code.
 * The panel is on its side: picture (x, y) is at frame[x * 480 + 479 - y], so everything is drawn column by column. */
#define _GNU_SOURCE
#include <ctype.h>
#include <dirent.h>
#include <dlfcn.h>
#include <errno.h>
#include <fcntl.h>
#include <linux/fb.h>
#include <math.h>
#include <pthread.h>
#include <sched.h>
#include <signal.h>
#include <stdarg.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <stddef.h>
#include <sys/ioctl.h>
#include <sys/ipc.h>
#include <sys/mman.h>
#include <sys/shm.h>
#include <sys/stat.h>
#include <sys/statvfs.h>
#include <sys/time.h>
#include <time.h>
#include <unistd.h>
#ifdef __mips__
#include <sys/cachectl.h>
#endif
#include "assets.h"
#include "../files/audio/drivers/sf3000_music.h"
#include "../files/audio/drivers/sf3000_tap.h"
#include <ft2build.h>
#include FT_FREETYPE_H
#define W 854
#define H 480
#define CARD "/mnt/sdcard/"
#define HOME CARD "retroarch/"
#define MINE HOME "menu/"
#define OPTS HOME "config/PCSX-ReARMed/PCSX-ReARMed.opt"
#define PSX1 "pcsx_rearmed_libretro.so"      /* the two PlayStation emulators: this one, or the other if chosen */
#define PSX2 HOME "cores/pcsx4all_libretro.so"
extern const uint8_t art[]; extern const int16_t pcm[];
__asm__(".section .rodata\n.balign 4\n.globl art\nart: .incbin \"masks.bin\"\n.balign 4\n.globl pcm\npcm: .incbin \"sounds.bin\"\n.previous\n");
enum { SELECT = 1, START = 8, UP = 0x10, RIGHT = 0x20, DOWN = 0x40, LEFT = 0x80, L2 = 0x100, R2 = 0x200, L1 = 0x400, R1 = 0x800, BTN_X = 0x1000, BTN_A = 0x2000, BTN_B = 0x4000, BTN_Y = 0x8000 };
static volatile sig_atomic_t stop;
static void on_signal(int s) { (void)s; stop = 1; }

/* ---- time: real, or a fixed step per picture for making preview films */
static int film_ms; static uint32_t film_now;
static uint32_t now_ms(void) { struct timespec t; if (film_ms) return film_now; clock_gettime(CLOCK_MONOTONIC, &t); return t.tv_sec * 1000u + t.tv_nsec / 1000000; }

/* ---- screen: 16-bit, up to three pages */
static struct { int fd, pages, page; uint16_t *mem, *px, *copy, *hw; size_t size; struct fb_var_screeninfo var; } fb;
/* Settings > Video Settings > Orientation. The console held the other way up means a picture that starts at the other end of the memory, and a D-pad that is the other way round.
 * The menu, which has no time to spare, paints straight in that direction (ink_back). Music, films and books paint as always into a copy (fb.mem is that then, fb.hw the screen), and every picture is turned on its way out */
#define TURNED "/tmp/turn"
static int turned, ink_back, turn_copy;
static void turned_read(void) { FILE *h = fopen(TURNED, "r"); turned = 0; if (h) { turned = fgetc(h) == '1'; fclose(h); } }
static void upright(uint16_t *to, const uint16_t *from) { uint32_t *d = (uint32_t *)to; const uint32_t *s = (const uint32_t *)from + W * H / 2; int i; for (i = 0; i < W * H / 2; i += 2) { uint32_t a = s[-1], b = s[-2]; s -= 2; d[i] = a << 16 | a >> 16; d[i + 1] = b << 16 | b >> 16; } }      /* from one to the other, either way */
static void page_out(int page) { uint16_t *to = fb.hw + (size_t)W * H * page; if (fb.copy) upright(to, fb.mem + (size_t)W * H * page);
#ifdef __mips__
   cacheflush((char *)to, W * H * 2, DCACHE);
#endif
}
static inline uint16_t *line_at(int x) { return ink_back ? fb.px + (ptrdiff_t)(W - 1 - x) * H + H - 1 : fb.px + (ptrdiff_t)x * H; }      /* where column x of the picture has its lowest point; the next one up is after it, or before it with ink_back */
/* From one program to the next without a black screen. Who leaves lets its last picture stand on all pages, and notes in /tmp/wave where the waves are and how bright.
 * Who comes finds the note, clears nothing, and lets its own first picture grow out of that one. /tmp/plate.raw is the bare background, for RetroArch to leave behind (sf3000_gfx.c) */
#define WAVE "/tmp/wave"
#define PLATE "/tmp/plate.raw"
#define PLATE_AT "/tmp/plate.at"
static uint32_t wave_at = 5200; static float wave_light = .75f; static int wave_on;      /* 1: the picture of the program before is still there */
static uint16_t *fade_old;      /* the next picture grows out of this one */
static void wave_note(const char *file, uint32_t ms, float light) { FILE *h = fopen(file, "w"); if (h) { fprintf(h, "%u %d\n", ms, (int)(light * 100 + .5f)); fclose(h); } }
static int screen_open(void)
{
   struct fb_fix_screeninfo fix; uint16_t sc[4] = { H, W, H, W }; uint32_t info[3] = { 1, 0, 0 }; int d, kept = 0;
   if ((fb.fd = open("/dev/fb0", O_RDWR)) < 0 || ioctl(fb.fd, FBIOGET_VSCREENINFO, &fb.var) < 0) return 0;
   { FILE *h = fopen(WAVE, "r"); unsigned a; int b, c = 0; if (h) { if (fscanf(h, "%u %d %d", &a, &b, &c) == 3) kept = c == 1 && fb.var.xres == H && fb.var.xres_virtual == H && fb.var.yres == W && fb.var.yres_virtual == W * 3 && fb.var.bits_per_pixel == 16; fclose(h); } }      /* the screen is still as our own menu or media program set it: not again, it could go black for a moment */
   fb.var.xres = fb.var.xres_virtual = H; fb.var.yres = W; fb.var.xoffset = fb.var.yoffset = 0; fb.var.bits_per_pixel = 16;
   fb.var.red.offset = 11; fb.var.red.length = 5; fb.var.green.offset = 5; fb.var.green.length = 6; fb.var.blue.offset = 0; fb.var.blue.length = 5; fb.var.transp.offset = fb.var.transp.length = 0;
   for (fb.pages = 3; fb.pages; fb.pages--) { fb.var.yres_virtual = W * fb.pages; if (kept || !ioctl(fb.fd, FBIOPUT_VSCREENINFO, &fb.var)) break; }
   if (!fb.pages || ioctl(fb.fd, FBIOGET_FSCREENINFO, &fix) < 0) return 0;
   while (fb.pages > 1 && (size_t)W * H * 2 * fb.pages > fix.smem_len) fb.pages--;
   if ((size_t)W * H * 2 > fix.smem_len) return 0;
   if (!kept && (d = open("/dev/dis", O_RDWR)) >= 0) { if (!ioctl(d, 0xc00c0e0cU, info) && info[2] & 0xffff && info[2] >> 16) { sc[2] = info[2] & 0xffff; sc[3] = info[2] >> 16; } close(d); }
   if (!kept) { ioctl(fb.fd, 0x20000d04U, 1); ioctl(fb.fd, 0x80080d00U, sc); }      /* let the display fill the panel */
   fb.size = fix.smem_len; fb.mem = mmap(NULL, fb.size, PROT_READ | PROT_WRITE, MAP_SHARED, fb.fd, 0);
   if (fb.mem == MAP_FAILED) return 0;
   fb.hw = fb.mem; fb.copy = NULL; if (turned && turn_copy && (fb.copy = calloc((size_t)W * H * fb.pages, 2))) fb.mem = fb.copy;
   ink_back = turned && !fb.copy;
   /* The stock menu switches this layer off before it starts anything, so it has to be switched on again: clean first, so no old picture shows */
   { FILE *h = fopen(WAVE, "r"); unsigned ms; int light; wave_on = 0; if (h) { if (fscanf(h, "%u %d", &ms, &light) == 2 && fb.pages == 3) { wave_on = 1; wave_at = ms; wave_light = light / 100.f; } fclose(h); unlink(WAVE); } }
   if (!wave_on) memset(fb.hw, 0, fb.size); else if (fb.copy) for (d = 0; d < fb.pages; d++) upright(fb.mem + (size_t)W * H * d, fb.hw + (size_t)W * H * d);
#ifdef __mips__
   cacheflush((char *)fb.hw, fb.size, DCACHE);
#endif
   d = ioctl(fb.fd, FBIOPAN_DISPLAY, &fb.var); fprintf(stderr, "[front] screen: %s, show page %d, switch on %d, %d-byte lines\n", kept ? "as it was" : "set up", d, ioctl(fb.fd, FBIOBLANK, FB_BLANK_UNBLANK), (int)fix.line_length);
   fb.px = fb.mem + (size_t)W * H * (fb.page = fb.pages > 1); return 1;
}
static void screen_flip(void)
{
   uint32_t zero = 0; page_out(fb.page);
   fb.var.yoffset = fb.page * W; ioctl(fb.fd, FBIOPAN_DISPLAY, &fb.var); ioctl(fb.fd, 0x80044620U, &zero);
   fb.page = (fb.page + 1) % fb.pages; fb.px = fb.mem + (size_t)W * H * fb.page; film_now += film_ms;
}
static const uint16_t *screen_seen(void) { return fb.mem + (size_t)W * H * ((fb.page + fb.pages - 1) % fb.pages); }      /* the picture on show */
static void screen_show(void)
{
   uint16_t *to, *from = fade_old; uint32_t t0; int i; fade_old = NULL;
   if (from && (to = malloc(W * H * 2)))
   {
      memcpy(to, fb.px, W * H * 2); t0 = now_ms();
      for (;;)
      {
         uint32_t v = (now_ms() - t0) * 32 / 240, *d = (uint32_t *)fb.px; const uint32_t *a = (const uint32_t *)from, *b = (const uint32_t *)to; if (v >= 32 || film_ms) break;
         for (i = 0; i < W * H / 2; i++)      /* two points at a time */
         {
            uint32_t p = a[i], q = b[i], l, h; if (p == q) { d[i] = p; continue; }
            l = ((p & 0x07e0f81f) * (32 - v) + (q & 0x07e0f81f) * v) >> 5 & 0x07e0f81f; h = ((p >> 5 & 0x07c0f83f) * (32 - v) + (q >> 5 & 0x07c0f83f) * v) & 0xf81f07e0; d[i] = l | h;
         }
         screen_flip();
      }
      memcpy(fb.px, to, W * H * 2); free(to);
   }
   free(from); screen_flip();
}
static void screen_fade(void) { if (!fade_old && (fade_old = malloc(W * H * 2))) memcpy(fade_old, screen_seen(), W * H * 2); }      /* from what is on show now */
static void screen_stay(uint32_t ms, float light)      /* the last thing a program does with the screen */
{
   int i, seen = (fb.page + fb.pages - 1) % fb.pages; if (fb.pages != 3) return;
   for (i = 0; i < 3; i++) if (i != seen) memcpy(fb.mem + (size_t)W * H * i, fb.mem + (size_t)W * H * seen, W * H * 2);
   for (i = 0; i < 3; i++) page_out(i);
   wave_note(WAVE, ms, light); { FILE *h = fopen(WAVE, "a"); if (h) { fputs("1\n", h); fclose(h); } }      /* 1: the screen need not be set up again. RetroArch leaves this out */
}

/* The picture on show, checked: the screen reads the memory itself, not the processor's cache, and a still picture is the only one there is time to check.
 * A second view of the same memory, past the cache, shows what the screen really gets; anything that differs is put right. Returns how many pairs of points did. */
static int screen_check(void)
{
   static volatile uint32_t *raw; static int no; const uint32_t *want; volatile uint32_t *is; int i, bad = 0; size_t at = (size_t)W * H * 2 * ((fb.page + fb.pages - 1) % fb.pages);
   if (no || fb.copy) return 0;
   if (!raw)
   {
      struct fb_fix_screeninfo f; int d; void *m; no = 1;
      if (ioctl(fb.fd, FBIOGET_FSCREENINFO, &f) || !f.smem_start || (d = open("/dev/mem", O_RDWR | O_SYNC)) < 0) return 0;
      m = mmap(NULL, (size_t)W * H * 2 * fb.pages, PROT_READ | PROT_WRITE, MAP_SHARED, d, f.smem_start); close(d); if (m == MAP_FAILED) return 0; raw = m; no = 0;
   }
   want = (const uint32_t *)((char *)fb.mem + at); is = raw + at / 4; for (i = 0; i < W * H / 2; i++) if (is[i] != want[i]) { is[i] = want[i]; bad++; }
   return bad;
}

/* ---- music in the background: a player program puts it in shared memory, and the sound thread below adds it */
static sf_music_t *mus; static volatile int mus_run = 1; static int mus_gain;
static int music_there(void)      /* is there a player? */
{
   static uint32_t at; static int was; uint32_t t = now_ms() | 1; if (at && t - at < 500 && !(mus && !mus->pid)) return was;
   at = t; if (!mus) mus = sf_music_map(1); return was = sf_music_alive(mus);
}
static int music_feed(int16_t (*to)[2], int n) { return mus && mus->pid && sf_music_take(mus, to, n, sf_music_level(mus->volume, 256), mus_run, &mus_gain); }

/* ---- sound: one thread mixes short clips and stays about 60 ms ahead */
static struct { pthread_mutex_t lock; pthread_t thread; int fd, on, broken, late; volatile int quit, rest; struct { const int16_t *p; unsigned left; } v[4]; } snd = { .lock = PTHREAD_MUTEX_INITIALIZER, .fd = -1 };
static int put_all(const void *d, size_t n)
{
   const char *p = d; int tries = 0;
   while (n) { ssize_t k = write(snd.fd, p, n); if (k > 0) { p += k; n -= k; tries = 0; } else if (k < 0 && errno == EINTR) continue; else if (++tries < 100) usleep(5000); else return 0; }
   return 1;
}
static int device_open(void)
{
   uint8_t c[0x278] = { 0 }; uint32_t v;
   if ((snd.fd = open("/dev/auddec", O_RDWR)) < 0) return 0;
   c[2] = 16; c[3] = 2; v = 0x10000; memcpy(c + 4, &v, 4); v = 48000; memcpy(c + 0xc, &v, 4); v = 1; memcpy(c + 0x18, &v, 4); v = 100; memcpy(c + 0x1c, &v, 4); memcpy(c + 0x244, &v, 4);
   if (ioctl(snd.fd, 0x82780301U, c)) { close(snd.fd); snd.fd = -1; return 0; }
   ioctl(snd.fd, 0x20000304U, 0); return 1;
}
/* A program with sound of its own (music, films) adds it here: 48000 Hz, two channels. Returns 0 when it had nothing. */
static int (*volatile snd_feed)(int16_t (*to)[2], int n); static volatile float snd_ahead;
/* A steady stream, mostly silence, so that every sound comes after the same short wait. */
#define AHEAD (110.0 + snd_ahead)      /* ms sent before they are heard */
static void *sound_loop(void *x)
{
   static struct { uint32_t h[4]; int16_t s[512][2]; } b; struct timespec t; double due = 0, fresh = 0; sf_tap_t *tap = sf_tap_map(); struct sched_param top = { .sched_priority = 20 }; (void)x;
   pthread_setschedparam(pthread_self(), SCHED_RR, &top);      /* before the drawing, which would otherwise make it late */
   while (!snd.quit)
   {
      int i, k, busy = 0; double now;
      if (snd.rest) { if (snd.fd >= 0) { close(snd.fd); snd.fd = -1; } usleep(20000); due = 0; continue; }      /* asleep */
      if (snd.fd < 0 && !device_open()) { usleep(300000); continue; }
      memset(b.s, 0, sizeof(b.s)); busy = snd_feed ? snd_feed(b.s, 512) : music_feed(b.s, 512);
      pthread_mutex_lock(&snd.lock);
      for (k = 0; k < 4; k++) if (snd.v[k].left) for (busy = 1, i = 0; i < 512 && snd.v[k].left; i++, snd.v[k].left--) { int e, add = *snd.v[k].p++; for (e = 0; e < 2; e++) { int s = b.s[i][e] + add; b.s[i][e] = s > 32767 ? 32767 : s < -32768 ? -32768 : s; } }
      pthread_mutex_unlock(&snd.lock);
      b.h[0] = 0xffffffff; b.h[1] = b.h[3] = 0; b.h[2] = sizeof(b.s);
      /* Two writes, never one: the device keeps every write in slots of 32 bytes and reads the header and the sound separately. */
      if (!put_all(b.h, sizeof(b.h)) || !put_all(b.s, sizeof(b.s))) { if (!snd.broken++) fprintf(stderr, "[front] sound device stopped taking data (%s), opening it again\n", strerror(errno)); close(snd.fd); snd.fd = -1; due = 0; pthread_mutex_lock(&snd.lock); for (k = 0; k < 4; k++) snd.v[k].left = 0; pthread_mutex_unlock(&snd.lock); usleep(20000); continue; }
      clock_gettime(CLOCK_MONOTONIC, &t); now = t.tv_sec * 1e3 + t.tv_nsec / 1e6;
      if (due < now) { if (due) snd.late++; due = fresh = now; }
      sf_tap_put(tap, b.s, 512, 48000, (int64_t)(due * 1000));      /* for the recorder */
      due += 512 / 48.0;
      if (!busy && now - fresh > 60000) { usleep((useconds_t)((due - now + 30) * 1000)); due = 0; continue; }      /* once a minute, in silence: line the clocks up again */
      if (due - now > AHEAD) usleep((useconds_t)((due - now - AHEAD) * 1000));
   }
   return NULL;
}
static void sound_open(void)
{
   uint8_t vol = 0; int s; if (!device_open()) return;
   if ((s = open("/dev/sndC0i2so", O_WRONLY)) >= 0) { if (!ioctl(s, 0x4001080cU, &vol) && vol <= 100) ioctl(s, 0x8001080bU, &vol); ioctl(s, 0x2000080fU, 0); close(s); }
   { pthread_attr_t a; pthread_attr_init(&a); pthread_attr_setstacksize(&a, 128 << 10); snd.on = !pthread_create(&snd.thread, &a, sound_loop, NULL); }
}
static int set_sound = 1, set_intro = 1, set_theme, set_fast, set_resume, set_psx /* 1 pcsx4all */, set_achieve = 1, set_rec = 1 /* 0 smooth game, 1 balanced, 2 best picture */, set_recsnd /* 1 compact */, set_level = -1 /* brightness, per cent */, set_low /* 0 automatic, 1 on, 2 off */;
static void play(snd_t s)
{
   int k, best = 0;
   if (!snd.on || !set_sound) return;
   pthread_mutex_lock(&snd.lock); for (k = 1; k < 4; k++) if (snd.v[k].left < snd.v[best].left) best = k;
   snd.v[best].p = pcm + s.at; snd.v[best].left = s.len; pthread_mutex_unlock(&snd.lock);
}
static void sound_close(void)
{
   if (snd.on && !snd_feed && mus && mus->pid && mus->on) { mus_run = 0; usleep(130000); }      /* let the music fade before the next program goes on with it */
   if (snd.on) { snd.quit = 1; pthread_join(snd.thread, NULL); }
   if (snd.fd >= 0) close(snd.fd);
}

/* ---- drawing */
static const struct { const char *name; uint8_t c[4][3]; } themes[] = {   /* dark, middle, light, brightest */
   { "Ocean",  { { 2, 10, 28 }, { 8, 62, 128 },  { 70, 170, 220 },  { 225, 250, 255 } } }, { "Dusk",   { { 14, 6, 32 }, { 84, 38, 132 }, { 200, 112, 200 }, { 255, 232, 250 } } },
   { "Forest", { { 2, 18, 16 }, { 10, 88, 66 },  { 104, 196, 130 }, { 236, 255, 226 } } }, { "Ember",  { { 28, 6, 6 },  { 140, 40, 20 }, { 240, 148, 60 },  { 255, 246, 214 } } },
   { "Rose",   { { 28, 6, 18 }, { 144, 34, 78 }, { 240, 130, 160 }, { 255, 236, 240 } } }, { "Slate",  { { 10, 13, 18 }, { 58, 70, 86 }, { 150, 166, 184 }, { 246, 250, 255 } } } };
#define THEMES (int)(sizeof(themes) / sizeof(*themes))
static uint16_t pal[4][4][256]; static uint8_t base[64][H], fall[2][128 * 16]; static int16_t wavy[1024];
static float clampf(float v, float a, float b) { return v < a ? a : v > b ? b : v; }
static float ease(float t) { t = clampf(t, 0, 1); return t * t * (3 - 2 * t); }
static const uint8_t bayer[4][4] = { { 0, 8, 2, 10 }, { 12, 4, 14, 6 }, { 3, 11, 1, 9 }, { 15, 7, 13, 5 } };
static void set_light(float light)      /* 0 = black, 1 = normal. Spreads the 16-bit steps out so they do not band */
{
   static float had = -1; static int had_theme = -1; int i, k, x, y;
   if (light == had && set_theme == had_theme) return;
   had = light; had_theme = set_theme;
   for (i = 0; i < 256; i++)
   {
      static const float at[4] = { 0, 90, 190, 255 }; float c[3]; int s = i < 90 ? 0 : i < 190 ? 1 : 2; float t = (i - at[s]) / (at[s + 1] - at[s]);
      for (k = 0; k < 3; k++) c[k] = (themes[set_theme].c[s][k] * (1 - t) + themes[set_theme].c[s + 1][k] * t) * light;
      for (x = 0; x < 4; x++) for (y = 0; y < 4; y++)
      {
         float d = bayer[x][y] / 16.f; int r = (int)(c[0] / 255 * 31 + d), g = (int)(c[1] / 255 * 63 + d), b = (int)(c[2] / 255 * 31 + d);
         pal[x][y][i] = (r > 31 ? 31 : r) << 11 | (g > 63 ? 63 : g) << 5 | (b > 31 ? 31 : b);
      }
   }
}
static void tables(void)
{
   int i, j;
   for (i = 0; i < 1024; i++) wavy[i] = (int16_t)lrintf(sinf(i * (float)M_PI / 512) * 4096);
   for (i = 0; i < 128 * 16; i++) { float d = i / 16.f; fall[0][i] = (uint8_t)(clampf(d / 1.6f, 0, 1) * powf(1 - d / 128, 2.4f) * 78); fall[1][i] = (uint8_t)(clampf(d / 1.6f, 0, 1) * powf(1 - d / 128, 3.5f) * 120); }
   for (j = 0; j < 64; j++) for (i = 0; i < H; i++) { int y = H - 1 - i; base[j][i] = (uint8_t)(16 + 46.f * y / H + 26.f * (1 - fabsf(j - 40.f) / 40) * (float)y / H); }
}
/* Slow folds of light over a soft slope. reach: how far the light has spread from the middle, 0..1 */
static void backdrop(uint32_t ms, float reach, float power)
{
   static const struct { int y, a1, f1, s1, a2, f2, s2, kind, down; } fold[4] = { { 318, 46, 190, 23, 16, 420, -31, 0, 1 }, { 338, 38, 230, -17, 22, 330, 27, 1, 0 }, { 352, 54, 150, 13, 12, 510, 37, 0, 0 }, { 372, 30, 270, -29, 18, 370, -11, 1, 1 } };
   int x, k, i;
   for (x = 0; x < W; x++)
   {
      uint8_t col[H]; uint16_t *d = line_at(x); const uint16_t *p0 = pal[x & 3][0], *p1 = pal[x & 3][1], *p2 = pal[x & 3][2], *p3 = pal[x & 3][3]; int show = (int)(256 * power);
      memcpy(col, base[x * 64 / W], H);
      if (reach < 1) { float e = (reach * 560 - abs(x - W / 2)) / 130; show = (int)(ease(e) * show); }
      if (show) for (k = 0; k < 4; k++)
      {
         int y16 = fold[k].y * 16 + ((fold[k].a1 * wavy[(x * fold[k].f1 / 256 + (int)(ms / 1000.f * fold[k].s1)) & 1023] + fold[k].a2 * wavy[(x * fold[k].f2 / 256 + (int)(ms / 1000.f * fold[k].s2)) & 1023]) >> 8);
         const uint8_t *f = fall[fold[k].kind]; int from, step, n;
         /* the sharp edge is at y16; the light fades away below it or above it */
         if (fold[k].down) { from = H - 1 - ((y16 + 15) >> 4); f += ((y16 + 15) >> 4) * 16 - y16; step = -1; }
         else { from = H - 1 - (y16 >> 4); f += y16 & 15; step = 1; }
         for (n = 0; n < 127 && from >= 0 && from < H; n++, from += step, f += 16) { int v = col[from] + (*f * show >> 8); col[from] = v > 255 ? 255 : v; }
      }
      if (ink_back) for (i = 0; i < H; i += 4) { d[-i] = p0[col[i]]; d[-i - 1] = p1[col[i + 1]]; d[-i - 2] = p2[col[i + 2]]; d[-i - 3] = p3[col[i + 3]]; }
      else for (i = 0; i < H; i += 4) { d[i] = p0[col[i]]; d[i + 1] = p1[col[i + 1]]; d[i + 2] = p2[col[i + 2]]; d[i + 3] = p3[col[i + 3]]; }
   }
}
/* On the console a decimal number given to a drawing step, or kept while one works, is lost now and then (titles in build 1132, the digits of the passcode screen in 1134; README, update 18).
 * So strengths become whole numbers, 0 to 256, right where they are worked out: the steps with a float are only a coat over the _ink ones */
#define COAT static inline __attribute__((always_inline, unused))
COAT int parts(float strength) { return strength <= 0 ? 0 : strength >= 1 ? 256 : (int)(strength * 256); }
/* one colour through a mask, s of 256 strong. Whole numbers only from here on: on the console the big title was sometimes not painted at all (update 17) */
static inline __attribute__((always_inline)) void paint_way(const mask_t *m, const uint8_t *bits, int x, int y, int s, uint32_t ink, const int up)
{
   int cx, i, lo = 0, hi = m->h, foot = H - y - m->h;
   if (s <= 0) return;
   if (foot < 0) lo = -foot;
   if (foot + hi > H) hi = H - foot;
   for (cx = 0; cx < m->w; cx++)
   {
      const uint8_t *a = bits + cx * m->h; uint16_t *d = line_at(x + cx) + up * foot; const uint8_t *grain = bayer[cx & 3];
      if (x + cx < 0 || x + cx >= W) continue;
      for (i = lo; i < hi; i++)
      {
         uint32_t v = (a[i] * s + 64 + grain[i & 3] * 128) >> 11, b;
         if (!v) continue;
         b = (d[up * i] | (uint32_t)d[up * i] << 16) & 0x07e0f81f; b = ((b * (32 - v) + ink * v) >> 5) & 0x07e0f81f; d[up * i] = b | b >> 16;
      }
   }
}
static void paint_ink(const mask_t *m, const uint8_t *bits, int x, int y, int s, uint32_t ink) { if (ink_back) paint_way(m, bits, x, y, s, ink, -1); else paint_way(m, bits, x, y, s, ink, 1); }
COAT void paint_mask(const mask_t *m, const uint8_t *bits, int x, int y, float strength, uint32_t ink) { paint_ink(m, bits, x, y, parts(strength), ink); }
static void paint_id(int id, int x, int y, int s, uint32_t ink) { paint_ink(&masks[id], art + masks[id].at, x, y, s, ink); }
COAT void paint(int id, int x, int y, float strength, uint32_t ink) { paint_id(id, x, y, parts(strength), ink); }
COAT void stamp(int id, int x, int y, float strength) { paint_id(id, x, y, parts(strength), 0x07e0f81f); }
#define INK(r, g, b) ((((r) >> 3 << 11 | (g) >> 2 << 5 | (b) >> 3) | ((r) >> 3 << 11 | (g) >> 2 << 5 | (b) >> 3) << 16) & 0x07e0f81fu)
#define WHITE_INK 0x07e0f81fu
#define RED_INK INK(255, 72, 60)
static void fill_ink(int x, int y, int w, int h, int r, int s, uint32_t ink)      /* a rectangle with round corners */
{
   int cx, i, v = s / 8, up = ink_back ? -1 : 1;
   for (cx = 0; cx < w; cx++)
   {
      int e = cx < r ? r - cx : cx >= w - r ? cx - (w - r) + 1 : 0, cut = e ? r - (int)sqrtf((float)(r * r - e * e)) : 0; uint16_t *d;
      if (x + cx < 0 || x + cx >= W) continue;
      d = line_at(x + cx) + up * (H - y - h + cut);
      if (up < 0) for (i = cut; i < h - cut; i++, d--) { uint32_t b = (*d | (uint32_t)*d << 16) & 0x07e0f81f; b = ((b * (32 - v) + ink * v) >> 5) & 0x07e0f81f; *d = b | b >> 16; }
      else for (d -= cut, i = cut; i < h - cut; i++) { uint32_t b = (d[i] | (uint32_t)d[i] << 16) & 0x07e0f81f; b = ((b * (32 - v) + ink * v) >> 5) & 0x07e0f81f; d[i] = b | b >> 16; }
   }
}
COAT void fill(int x, int y, int w, int h, int r, float strength, uint32_t ink) { fill_ink(x, y, w, h, r, parts(strength), ink); }
static float shade;      /* a soft shadow behind letters, for when the light passes behind them */
#include "simple.h"
#include "lang.h"
/* Our own letters end at 255. Names in other scripts are drawn with the fonts on the card: the reader's, then the original menu's, which has Chinese */
typedef struct { uint32_t key; mask_t m; uint8_t *bits; } rare_t;
#define RARE 4096      /* places; a power of two */
static struct { int state, n; volatile int busy; FT_Library lib; FT_Face face[3]; rare_t all[RARE]; FT_Error (*init)(FT_Library *); FT_Error (*open)(FT_Library, const char *, FT_Long, FT_Face *); FT_Error (*size)(FT_Face, FT_UInt, FT_UInt); FT_UInt (*find)(FT_Face, FT_ULong); FT_Error (*load)(FT_Face, FT_UInt, FT_Int32); } rare;
static int rare_open(void)
{
   void *l; if (rare.state) return rare.state > 0; rare.state = -1; if (!(l = dlopen("libfreetype.so.6", RTLD_NOW))) { fprintf(stderr, "[front] letters: %s\n", dlerror()); return 0; }
   *(void **)&rare.init = dlsym(l, "FT_Init_FreeType"); *(void **)&rare.open = dlsym(l, "FT_New_Face"); *(void **)&rare.size = dlsym(l, "FT_Set_Pixel_Sizes"); *(void **)&rare.find = dlsym(l, "FT_Get_Char_Index"); *(void **)&rare.load = dlsym(l, "FT_Load_Glyph");
   if (!rare.init || !rare.open || !rare.size || !rare.find || !rare.load || rare.init(&rare.lib)) return 0;
   if (rare.open(rare.lib, MINE "fonts/DejaVuSans.ttf", 0, &rare.face[0])) rare.face[0] = NULL; if (rare.open(rare.lib, CARD "cubegm/font.ttf", 0, &rare.face[1])) rare.face[1] = NULL; if (rare.open(rare.lib, CARD "cubegm/Arial_kr.ttf", 0, &rare.face[2])) rare.face[2] = NULL;      /* Korean */
   if (!rare.face[0] && !rare.face[1] && !rare.face[2]) return 0; rare.state = 1; return 1;
}
static __thread int rare_worker;      /* the thread that loads letters ahead (letters_ahead in front.c): opening the big font on the card takes half a second */
static const mask_t *letter(int font, unsigned c, const uint8_t **bits)
{
   uint32_t key = c | (uint32_t)(font + 1) << 21, i; rare_t *r; int k, x, y, px = font == FONT_BIG ? 27 : font == FONT_MID ? 20 : 15; unsigned id = 0; FT_GlyphSlot g; const mask_t *q = &masks[font + '?' - 32];
   if (c < 256) { q = &masks[font + c - 32]; *bits = art + q->at; return q; } *bits = art + q->at;
   for (i = key * 2654435761u >> 20; rare.all[i].key; i = (i + 1) & (RARE - 1)) if (rare.all[i].key == key) { r = &rare.all[i]; if (r->bits) *bits = r->bits; return r->bits || !r->m.adv ? r->bits ? &r->m : q : &r->m; }
   if (rare.busy && !rare_worker) { static mask_t gap[3]; mask_t *m = &gap[px == 27 ? 0 : px == 20]; m->adv = px; return m; }      /* on its way: an empty place meanwhile */
   if (!rare_open()) return q;
   if (rare.n > 3000) { for (k = 0; k < RARE; k++) free(rare.all[k].bits); memset(rare.all, 0, sizeof(rare.all)); rare.n = 0; i = key * 2654435761u >> 20; }
   r = &rare.all[i]; memset(r, 0, sizeof(*r)); rare.n++; if (!rare_worker) r->key = key; for (k = 0; k < 3 && !id; k++) if (rare.face[k]) id = rare.find(rare.face[k], c); if (!id) { r->key = key; return q; } k--;
   if (rare.size(rare.face[k], 0, px) || rare.load(rare.face[k], id, FT_LOAD_RENDER | FT_LOAD_TARGET_LIGHT)) { r->key = key; return q; } g = rare.face[k]->glyph; if (g->bitmap.pixel_mode != FT_PIXEL_MODE_GRAY) { r->key = key; return q; }
   r->m.w = g->bitmap.width; r->m.h = g->bitmap.rows; r->m.x = g->bitmap_left; r->m.y = (font == FONT_BIG ? 26 : font == FONT_MID ? 19 : 14) - g->bitmap_top + (k == 1 ? px * 3 / 20 : k == 2 ? (px + 4) / 10 : 0);      /* the console's Chinese and Korean fonts stand too high */ r->m.adv = (g->advance.x + 32) >> 6;
   if (r->m.w && r->m.h && (r->bits = malloc(r->m.w * r->m.h))) { for (x = 0; x < r->m.w; x++) for (y = 0; y < r->m.h; y++) r->bits[x * r->m.h + r->m.h - 1 - y] = g->bitmap.buffer[y * g->bitmap.pitch + x]; *bits = r->bits; } else r->m.w = r->m.h = 0;
   __sync_synchronize(); r->key = key;      /* last: the other thread may be looking */
   return &r->m;
}
/* The chosen language's letters: worked out once, then kept in memory for every program that follows (/tmp/letters, gone when the console is switched off) */
#define LETTERS "/tmp/letters"
typedef struct { uint32_t key; int w, h, x, y, adv; } kept_t;
static int letters_kept(int put)      /* 1: written, or read */
{
   char c[8] = "", want[8]; kept_t q; int i, ok = 0; FILE *h; snprintf(want, sizeof(want), "%-4s", lang_code()); if (!(h = fopen(put ? LETTERS ".new" : LETTERS, put ? "w" : "r"))) return 0;
   if (put) { ok = fwrite(want, 4, 1, h) == 1; for (i = 0; i < RARE && ok; i++) if (rare.all[i].key && rare.all[i].bits) { const mask_t *m = &rare.all[i].m; q.key = rare.all[i].key; q.w = m->w; q.h = m->h; q.x = m->x; q.y = m->y; q.adv = m->adv; ok = fwrite(&q, sizeof(q), 1, h) == 1 && fwrite(rare.all[i].bits, q.w * q.h, 1, h) == 1; } if (fclose(h)) ok = 0; if (ok) ok = !rename(LETTERS ".new", LETTERS); return ok; }
   if (fread(c, 4, 1, h) == 1 && !strcmp(c, want)) { ok = 1; while (rare.n < 3000 && fread(&q, sizeof(q), 1, h) == 1 && q.w > 0 && q.h > 0 && q.w < 200 && q.h < 200) { uint8_t *b = malloc(q.w * q.h); if (!b || fread(b, q.w * q.h, 1, h) != 1) { free(b); break; } for (i = q.key * 2654435761u >> 20; rare.all[i].key && rare.all[i].key != q.key; i = (i + 1) & (RARE - 1)) {} if (rare.all[i].key) { free(b); continue; } rare.all[i].m.w = q.w; rare.all[i].m.h = q.h; rare.all[i].m.x = q.x; rare.all[i].m.y = q.y; rare.all[i].m.adv = q.adv; rare.all[i].bits = b; rare.all[i].key = q.key; rare.n++; } }
   fclose(h); return ok;
}
static void letters_of(const char *s, int fonts) { const uint8_t *b; while (*s) { unsigned c = next_char(&s); if (c > 255) { if (fonts & 1) letter(FONT_SMALL, c, &b); if (fonts & 2) letter(FONT_MID, c, &b); if (fonts & 4) letter(FONT_BIG, c, &b); } } }
static void lang_letters(void)      /* before the first picture. The first time it reads the fonts on the card, which takes a moment for Chinese, Japanese and Korean */
{
   uint32_t t = now_ms(); if (!lang_now || !words.to || letters_kept(0)) return; letters_of(words.to, 7); letters_kept(1); fprintf(stderr, "[front] letters of %s: %d in %u ms\n", lang_code(), rare.n, now_ms() - t);
}
static const char *said(const char *s) { return text_raw ? s : tr(s); }      /* in the chosen language */
static int width(int font, const char *s) { int w = 0; const uint8_t *b; s = said(s); while (*s) w += letter(font, next_char(&s), &b)->adv; return w; }
static struct { int s, dark, cut, letters; } big;      /* how the last big line was drawn, for the log */
static int text_ink(int font, const char *s, int x, int y, int full, int dark, int limit)      /* returns the end */
{
   int dots = 3 * masks[font + '.' - 32].adv, cut, x0 = x; s = said(s); text_raw++; cut = limit && width(font, s) > limit; text_raw--; s = lang_turn(s);
   if (font == FONT_BIG) { big.s = full; big.dark = dark; big.cut = cut; big.letters = 0; }
#ifdef TITLE_FAULT      /* the bench: leave the title out now and then, as the console does */
   if (font == FONT_BIG && full == 256) { static int n; if (++n % TITLE_FAULT < 2) return x; }
#endif
   while (*s) { const uint8_t *b; const mask_t *m = letter(font, next_char(&s), &b); if (cut && x + m->adv - x0 > limit - dots) { int k; for (k = 0; k < 3; k++, x += dots / 3) paint_id(font + '.' - 32, x + masks[font + '.' - 32].x, y + masks[font + '.' - 32].y, full, 0x07e0f81f); break; } if (m->w) { big.letters++; paint_ink(m, b, x + m->x + 1, y + m->y + 2, dark, 0); paint_ink(m, b, x + m->x, y + m->y, full, 0x07e0f81f); } x += m->adv; }
   return x;
}

COAT int text(int font, const char *s, int x, int y, float strength, int limit) { return text_ink(font, s, x, y, parts(strength), shade > 0 ? parts(strength * shade) : 0, limit); }
/* Is this line really there, at full strength? Looks at the solid points of up to 12 letters. Returns how many are missing; *of: how many were looked at, *empty: letters without any solid point */
static int points_missing(const uint16_t *page, const mask_t *m, const uint8_t *b, int x, int y, int *of)      /* the same for one letter */
{
   int i, k, all = m->w * m->h, step = all / 6 + 1, got = 0, bad = 0;
   for (k = 0; k < step && got < 6; k++) for (i = k; i < all && got < 6; i += step) if (b[i] > 250) { int cx = x + i / m->h, row = H - y - m->h + i % m->h; if (cx >= 0 && cx < W && row >= 0 && row < H) { uint16_t v = page[ink_back ? W * H - 1 - cx * H - row : cx * H + row]; got++; if ((v >> 11) < 26 || (v >> 5 & 63) < 52 || (v & 31) < 26) bad++; } }
   *of = got; return bad;
}
__attribute__((unused)) static int line_missing(const uint16_t *page, int font, const char *s, int x, int y, int limit, int *of, int *empty)
{
   int n = 0, bad = 0, end = x + limit - 60; *empty = 0; s = lang_turn(said(s));
   while (*s && n < 12 * 6 && x < end)
   {
      const uint8_t *b; const mask_t *m = letter(font, next_char(&s), &b); int got;
      if (m->w) { bad += points_missing(page, m, b, x + m->x, y + m->y, &got); n += got; if (!got) ++*empty; }
      x += m->adv;
   }
   *of = n; return bad;
}

/* ---- the message service (osd.so inside cubevol): takes orders through a pipe, tells the state of the console in a small file */
static struct { int there, bat, mv, charge, low, light, card, base, menu, shots, cap, tune, rec; } osd = { .tune = 100, .bat = -1, .card = 1, .cap = 28 };
static void tell(const char *f, ...)
{
   char b[400]; va_list a; int d = open("/tmp/osd", O_WRONLY | O_NONBLOCK), n; if (d < 0) return;
   va_start(a, f); n = vsnprintf(b, sizeof(b) - 1, f, a); va_end(a); if (n > (int)sizeof(b) - 2) n = sizeof(b) - 2;
   b[n++] = '\n'; if (write(d, b, n) != n) {} close(d);
}
static void osd_read(void)
{
   FILE *h = fopen("/tmp/osd.state", "r"); int v[11], n; osd.rec = !access("/tmp/rec.on", F_OK); if (!h) { osd.there = 0; return; }
   if ((n = fscanf(h, "bat %d mv %d charge %d low %d light %d card %d base %d menu %d shots %d cap %d tune %d", v, v + 1, v + 2, v + 3, v + 4, v + 5, v + 6, v + 7, v + 8, v + 9, v + 10)) >= 8) { if (n > 10) osd.tune = v[10]; if (n > 9) osd.cap = v[9]; if (n > 8) osd.shots = v[8]; osd.there = 1; osd.bat = v[0]; osd.mv = v[1]; osd.charge = v[2]; osd.low = v[3]; osd.light = v[4]; osd.card = v[5]; osd.base = v[6]; osd.menu = v[7]; }
   fclose(h);
}

/* ---- the time. The console has no clock of its own: it goes on from the last time noted on the card */
#define SET_TIME 1735689600L      /* before this the clock is certainly not set */
static int clock_guess = 1;
static int clock_known(void) { return time(NULL) > SET_TIME; }
static char *trim(char *s) { char *e; while (isspace((uint8_t)*s)) s++; e = s + strlen(s); while (e > s && isspace((uint8_t)e[-1])) *--e = 0; return s; }
/* The card's driver writes its list of used space only when a file is closed or fsynced. After a delete or a swap neither happens, sync() does not reach it, and a power cut then leaves the old file's space marked as used for ever (tried on the real driver, test/exfat). So: fsync any file of the card */
static void card_settle(void) { int f = open(HOME "retroarch.cfg", O_RDONLY); if (f >= 0) { fsync(f); close(f); } sync(); }
/* small files: written aside, then swapped in, so a power cut cannot leave half of one */
static void save_file(const char *name, const char *data)
{
   char t[128], p[128]; FILE *h; snprintf(p, sizeof(p), MINE "%s", name); snprintf(t, sizeof(t), MINE "%s.new", name);
   if (!(h = fopen(t, "w"))) return;
   if (fputs(data, h) >= 0 && !fflush(h) && !fsync(fileno(h)) && !fclose(h) && !rename(t, p)) card_settle();
}
static const char *long_time(long s) { static char b[40]; if (s >= 3600) snprintf(b, sizeof(b), T("%ld h %ld min"), s / 3600, s / 60 % 60); else snprintf(b, sizeof(b), T("%ld min"), s / 60); return b; }
static void corner(float in)      /* top right: time, battery */
{
   char b[24]; int x = W - 58, low = osd.bat >= 0 && osd.bat <= 10 && !osd.charge; time_t s = time(NULL); struct tm m;
   int s95 = parts(in * .95f), s85 = parts(in * .85f), s40 = parts(in * .4f), dark = s85 / 2;
   if (osd.there && osd.bat >= 0)
   {
      paint_id(SIGN_BATTERY, x + 1, 15, s40, 0); paint_id(SIGN_BATTERY, x, 14, s95, low ? RED_INK : WHITE_INK); fill_ink(x + 4, 18, 1 + 22 * osd.bat / 100, 9, 1, s95, low ? RED_INK : WHITE_INK);
      if (osd.charge) { x -= 20; paint_id(SIGN_BOLT, x, 14, s95, WHITE_INK); }
      snprintf(b, sizeof(b), "%d%%", osd.bat); x -= width(FONT_SMALL, b) + 7; text_ink(FONT_SMALL, b, x, 14, s85, dark, 0); x -= 16;
      if (osd.low) { x -= 18; paint_id(SIGN_LEAF, x, 14, s95, WHITE_INK); x -= 14; }
   }
   if (clock_known()) { gmtime_r(&s, &m); snprintf(b, sizeof(b), "%s%d:%02d", clock_guess ? "~" : "", m.tm_hour, m.tm_min); x -= width(FONT_SMALL, b); text_ink(FONT_SMALL, b, x, 14, s85, dark, 0); }
}

static void middle_ink(int font, const char *s, int y, int full, int dark) { text_ink(font, s, (W - width(font, s)) / 2, y, full, dark, W - 80); }
COAT void middle(int font, const char *s, int y, float strength) { middle_ink(font, s, y, parts(strength), shade > 0 ? parts(strength * shade) : 0); }
/* ---- buttons: cubevol publishes them in shared memory */
static uint32_t pad_raw;      /* all that is down, also what the message service listens to */
static uint32_t buttons(void)
{
   static volatile uint32_t *w; static uint32_t tried; uint32_t t = now_ms();
   if (!w && (!tried || t - tried > 300)) { key_t k = ftok("/tmp/joy_key", 'a'); int id = k == -1 ? -1 : shmget(k, 4, 0666); void *p; tried = t | 1; if (id >= 0 && (p = shmat(id, NULL, SHM_RDONLY)) != (void *)-1) w = p; }
   /* R2 + Start takes a screenshot, or a recording when held (osd.so does that), so that Start is not for us */
   /* While there is music, L1 and R1 with a volume button are orders for the player (osd.so again). So they count when they are let go, and only if that was not the case */
   {
      static uint32_t hush, late, out, out_at; static int mark; uint32_t two, v = w ? *w & 0xffff : 0; if (turned) v = (v & ~0xf0u) | (v >> 2 & 0x30) | (v << 2 & 0xc0); pad_raw = v; if (!(v & START)) hush = 0; else if (v & R2) hush = START | R2;
      two = v & (L1 | R1);
      if ((mus && mus->pid) || late)
      {
         if (two & ~late) mark = mus ? mus->chord : 0;
         if (late & ~two) { if (mus && mus->chord != mark) out = 0; else { out = late & ~two; out_at = t; } }
         late = two; v &= ~(L1 | R1); if (out) { v |= out; if (t - out_at > 60) out = 0; }      /* seen at least once, and for as long as a short press */
      }
      return v & ~hush;
   }
}
