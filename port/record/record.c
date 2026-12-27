/* record.c : records the screen and the sound of the whole console into an AVI file that PCs play as it is (Motion JPEG and plain sound).
 *   record FILE.avi menu|game      until SIGTERM. Pictures are 428 wide and 240 high, or as few lines as the game really draws (Fast picture: 120 or 128; the picture says itself that its points are tall). Only the menu in "Best picture" is 854 x 480
 * menu/settings.txt: rec=0 smooth game, 1 balanced, 2 best picture; recsnd=0 plain sound, 1 a quarter of the size (IMA ADPCM, which players know)
 * SIGUSR1: now in the menu, SIGUSR2: now in a game. The same file goes on with pictures of the other size; its head names the first (players take a first picture of half the height for half of an interlaced one), and the largest in the unused part, for our own player
 * osd.so starts it (hold R2 + Start). It reads the picture that is on show and the copy of the sound left in sf3000_tap.h, and always gives way to the game: when there is no time, pictures are left out.
 * Ends with 0 saved, 2 no screen, 3 cannot write there, 4 writing failed on the way, 6 saved because the card is full, 7 saved because the file is full. */
#define _GNU_SOURCE
#include <errno.h>
#include <pthread.h>
#include <setjmp.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <sys/ioctl.h>
#include <sys/resource.h>
#include <sys/stat.h>
#include <sys/statvfs.h>
#include <time.h>
#include <linux/fb.h>
#include "jpeg.h"
#include "../files/audio/drivers/sf3000_tap.h"
#include "../osd/see.h"
#ifdef __mips__
#include <sys/cachectl.h>
#endif
#define FPS       30
#define PER       (48000 / FPS)       /* samples to a picture */
#define LAG       4                   /* the sound is written this many pictures later, when all of it is there */
#define RING      (4u << 20)
#define PIECE     (128u << 10)
#define HEAD      2048u
#define MAX_FILE  1900000000u         /* plain AVI files stop at 2 GB */
#define KEEP_FREE 200000000ull
#define REOPEN_US 20000000            /* the card only learns a file's size when it is closed */
static volatile sig_atomic_t stop; static volatile sig_atomic_t place; static void on_signal(int s) { if (s == SIGUSR1) place = 1; else if (s == SIGUSR2) place = 2; else stop = 1; }
static int64_t now_us(int clock) { struct timespec t; clock_gettime(clock, &t); return (int64_t)t.tv_sec * 1000000 + t.tv_nsec / 1000; }

/* ---- to the card, by a second thread, so that a slow moment of the card costs nothing */
static struct { pthread_mutex_t lock; pthread_cond_t more, room; uint32_t in, out; int closing, failed, fd; const char *path; int64_t busy; uint8_t b[RING]; } st = { .lock = PTHREAD_MUTEX_INITIALIZER, .more = PTHREAD_COND_INITIALIZER, .room = PTHREAD_COND_INITIALIZER };
static int put_all(int fd, const void *d, size_t n) { const char *p = d; while (n) { ssize_t k = write(fd, p, n); if (k < 0 && errno == EINTR) continue; if (k <= 0) return 0; p += k; n -= k; } return 1; }
static void *writer(void *x)
{
   int64_t opened = now_us(CLOCK_MONOTONIC); (void)x;
   for (;;)
   {
      uint32_t at, n; int64_t t; int ok = 1; pthread_mutex_lock(&st.lock); while (st.in - st.out < PIECE && !st.closing) pthread_cond_wait(&st.more, &st.lock); at = st.out & (RING - 1); n = st.in - st.out; pthread_mutex_unlock(&st.lock);
      if (!n) return NULL;
      if (n > PIECE) n = PIECE; if (n > RING - at) n = RING - at;
      t = now_us(CLOCK_MONOTONIC); if (!st.failed) ok = put_all(st.fd, st.b + at, n);
      if (ok && !st.failed && t - opened > REOPEN_US) { close(st.fd); ok = (st.fd = open(st.path, O_WRONLY | O_APPEND | O_CLOEXEC)) >= 0; opened = t; }      /* survives the power going off, up to here */
      st.busy += now_us(CLOCK_MONOTONIC) - t; pthread_mutex_lock(&st.lock); if (!ok) st.failed = 1; st.out += n; pthread_cond_signal(&st.room); pthread_mutex_unlock(&st.lock);
   }
}
static pthread_t writer_id;
static uint32_t waiting(void) { uint32_t n; pthread_mutex_lock(&st.lock); n = st.in - st.out; pthread_mutex_unlock(&st.lock); return n; }
static void give(const void *d, uint32_t n)
{
   uint32_t at, k; pthread_mutex_lock(&st.lock); while (RING - (st.in - st.out) < n) pthread_cond_wait(&st.room, &st.lock); at = st.in & (RING - 1); pthread_mutex_unlock(&st.lock);
   k = RING - at < n ? RING - at : n; memcpy(st.b + at, d, k); if (k < n) memcpy(st.b, (const char *)d + k, n - k);
   pthread_mutex_lock(&st.lock); st.in += n; if (st.in - st.out >= PIECE) pthread_cond_signal(&st.more); pthread_mutex_unlock(&st.lock);
}

/* ---- the two JPEG makers: jpeg_dsp.c needs the processor's special (DSP) instructions, jpeg.h runs everywhere */
void jpeg_fast_start(const jpeg_t *j); int jpeg_fast(jpeg_t *j, uint8_t *out, const uint16_t *page, const int *xm, const int *ym); int jpeg_fast_there(void);
static int quick, trial; static int64_t took[2]; static sigjmp_buf no_dsp;      /* trial: this many pictures are still made both ways, then the quicker way stays */
static void on_ill(int s) { (void)s; siglongjmp(no_dsp, 1); }
static void quick_find(void) { struct sigaction a, was; memset(&a, 0, sizeof(a)); a.sa_handler = on_ill; sigaction(SIGILL, &a, &was); if (!sigsetjmp(no_dsp, 1)) quick = jpeg_fast_there(); sigaction(SIGILL, &was, NULL); }

/* ---- what the owner chose in Video Settings */
static int mode = 1, compact;
static void settings(void) { char l[96]; FILE *f = fopen("/mnt/sdcard/retroarch/menu/settings.txt", "r"); if (!f) return; while (fgets(l, sizeof(l), f)) { if (!strncmp(l, "rec=", 4)) mode = l[4] == '0' ? 0 : l[4] == '2' ? 2 : 1; if (!strncmp(l, "recsnd=", 7)) compact = l[7] == '1'; } fclose(f); }

/* ---- the file */
#define PACK      1024                /* bytes in a block of compact sound, both sides */
#define PACKED    1017                /* samples in it */
typedef struct { uint32_t at, size; } entry_t;      /* top bit: sound */
static struct { int w, h, first_w, first_h, big_w, big_h, n, room; uint32_t size, frames, pictures, samples, packs, sound, largest; entry_t *e; } avi;
static uint8_t *u32(uint8_t *p, uint32_t v) { p[0] = v; p[1] = v >> 8; p[2] = v >> 16; p[3] = v >> 24; return p + 4; }
static uint8_t *u16(uint8_t *p, unsigned v) { p[0] = v; p[1] = v >> 8; return p + 2; }
static uint8_t *tag(uint8_t *p, const char *t, uint32_t v) { memcpy(p, t, 4); return u32(p + 4, v); }
static void chunk(int sound, const void *d, uint32_t n)
{
   uint8_t h[8]; if (avi.n == avi.room) { int m = avi.room ? avi.room * 2 : 8192; entry_t *e = realloc(avi.e, m * sizeof(*e)); if (e) { avi.e = e; avi.room = m; } }
   if (avi.n < avi.room) { avi.e[avi.n].at = avi.size; avi.e[avi.n++].size = n | (sound ? 0x80000000u : 0); }
   tag(h, sound ? "01wb" : "00dc", n); give(h, 8); if (n) give(d, n); if (n & 1) give("", 1); avi.size += 8 + n + (n & 1); if (sound) avi.sound += 8 + n;
}
static void header(uint8_t *h, uint32_t riff, uint32_t movi)      /* written with guesses at the start and with the real sizes at the end */
{
   uint8_t *p = h, *hdrl, *strl; uint32_t rate, k; memset(h, 0, HEAD);
   p = tag(p, "RIFF", riff); memcpy(p, "AVI ", 4); p += 4; hdrl = p; p = tag(p, "LIST", 0); memcpy(p, "hdrl", 4); p += 4;
   p = tag(p, "avih", 56); p = u32(p, 1000000 / FPS); p += 8; p = u32(p, 0x110); p = u32(p, avi.frames); p = u32(p, 0); p = u32(p, 2); p = u32(p, avi.largest); p = u32(p, avi.first_w); p = u32(p, avi.first_h); p += 16;
   strl = p; p = tag(p, "LIST", 0); memcpy(p, "strl", 4); p += 4; p = tag(p, "strh", 56); memcpy(p, "vidsMJPG", 8); p += 20;
   p = u32(p, 1); p = u32(p, FPS); p = u32(p, 0); p = u32(p, avi.frames); p = u32(p, avi.largest); p = u32(p, 0xffffffff); p = u32(p, 0); p = u32(p, 0); p = u16(p, avi.first_w); p = u16(p, avi.first_h);
   p = tag(p, "strf", 40); p = u32(p, 40); p = u32(p, avi.first_w); p = u32(p, avi.first_h); p = u16(p, 1); p = u16(p, 24); memcpy(p, "MJPG", 4); p += 4; p = u32(p, 854 * 480 * 3); p += 16; u32(strl + 4, p - strl - 8);
   strl = p; p = tag(p, "LIST", 0); memcpy(p, "strl", 4); p += 4; p = tag(p, "strh", 56); memcpy(p, "auds", 4); p += 20;
   k = compact ? PACK : 4; rate = compact ? 48000 * PACK / PACKED : 48000 * 4;
   p = u32(p, k); p = u32(p, rate); p = u32(p, 0); p = u32(p, compact ? avi.packs : avi.samples); p = u32(p, rate); p = u32(p, 0xffffffff); p = u32(p, k); p += 8;
   p = tag(p, "strf", compact ? 20 : 18); p = u16(p, compact ? 17 : 1); p = u16(p, 2); p = u32(p, 48000); p = u32(p, rate); p = u16(p, k); p = u16(p, compact ? 4 : 16); p = u16(p, compact ? 2 : 0); if (compact) p = u16(p, PACKED); u32(strl + 4, p - strl - 8); u32(hdrl + 4, p - hdrl - 8);
   u32(tag(tag(p, "JUNK", HEAD - 12 - 8 - (p - h)), "SFbg", avi.big_w), avi.big_h); p = tag(h + HEAD - 12, "LIST", movi); memcpy(p, "movi", 4);
}
static int finish(void)
{
   uint8_t h[HEAD], e[256 * 16]; int i, k, f, ok; uint32_t body = avi.size;
   pthread_mutex_lock(&st.lock); st.closing = 1; pthread_cond_signal(&st.more); pthread_mutex_unlock(&st.lock); pthread_join(writer_id, NULL);
   ok = !st.failed && st.fd >= 0; tag(h, "idx1", avi.n * 16); if (ok) ok = put_all(st.fd, h, 8);
   for (i = 0; ok && i < avi.n; ) { for (k = 0; k < 256 && i < avi.n; k++, i++) { int s = avi.e[i].size >> 31; u32(u32(tag(e + k * 16, s ? "01wb" : "00dc", s || (avi.e[i].size & 0x7fffffff) ? 0x10 : 0), avi.e[i].at - (HEAD - 4)), avi.e[i].size & 0x7fffffff); } ok = put_all(st.fd, e, k * 16); }
   if (st.fd >= 0 && close(st.fd)) ok = 0;
   if (ok && (f = open(st.path, O_WRONLY)) >= 0) { header(h, body + 8 + avi.n * 16 - 8, body - HEAD + 4); ok = put_all(f, h, HEAD) && !fsync(f); if (close(f)) ok = 0; } else ok = 0;
   return ok;
}

/* ---- the sound: each piece goes to its place on the recording's own time line, and what nobody filled stays silent */
#define LINE (128 << 10)
static struct { sf_tap_t *t; uint32_t mark; int64_t next, done; int16_t s[LINE][2]; int lost, moved; } au;
static void sound_take(int64_t t0)
{
   sf_tap_t *t = au.t; if (!t) return;
   while (au.mark != t->marks)
   {
      uint32_t i, at, n, rate; int64_t heard, to; __sync_synchronize();
      if (t->marks - au.mark > SF_TAP_MARKS - 8) { au.mark = t->marks - SF_TAP_MARKS / 2; au.lost++; }
      at = t->mark[au.mark % SF_TAP_MARKS].at; n = t->mark[au.mark % SF_TAP_MARKS].n; rate = t->mark[au.mark % SF_TAP_MARKS].rate; heard = t->mark[au.mark % SF_TAP_MARKS].heard; au.mark++;
      if (t->in - at > SF_TAP_RING - 4096 || rate < 8000 || rate > 192000) { au.lost++; continue; }
      to = (heard - t0) * 48 / 1000; if (llabs(to - au.next) < PER) to = au.next; else au.moved++;      /* goes on from the last piece, unless there really was a gap */
      n = (uint64_t)n * 48000 / rate; for (i = 0; i < n; i++) if (to + i >= au.done && to + i < au.done + LINE) memcpy(au.s[(to + i) & (LINE - 1)], t->s[(at + (rate == 48000 ? i : (uint32_t)((uint64_t)i * rate / 48000))) & (SF_TAP_RING - 1)], 4);
      au.next = to + n;
   }
}
/* IMA ADPCM: four bits say how far the next sample is from the one before */
static const int16_t steps[89] = { 7,8,9,10,11,12,13,14,16,17,19,21,23,25,28,31,34,37,41,45,50,55,60,66,73,80,88,97,107,118,130,143,157,173,190,209,230,253,279,307,337,371,408,449,494,544,598,658,724,796,876,963,1060,1166,1282,1411,1552,1707,1878,2066,2272,2499,2749,3024,3327,3660,4026,4428,4871,5358,5894,6484,7132,7845,8630,9493,10442,11487,12635,13899,15289,16818,18500,20350,22385,24623,27086,29794,32767 };
static const int8_t turns[8] = { -1, -1, -1, -1, 2, 4, 6, 8 };
static struct { int16_t s[PACKED + PER][2]; int n, at[2]; } pk;
static void pack(uint8_t *o)      /* the first PACKED samples of pk.s */
{
   int c, i, k; for (c = 0; c < 2; c++)
   {
      int was = pk.s[0][c], at = pk.at[c]; uint8_t *p = o + 4 * c; const int16_t *s = &pk.s[1][c]; p[0] = was; p[1] = was >> 8; p[2] = at; p[3] = 0; p += 8;
      for (i = 0; i < (PACKED - 1) / 8; i++, p += 8) for (k = 0; k < 8; k++, s += 2)
      {
         int step = steps[at], d = *s - was, v = 0, by = step >> 3; if (d < 0) { v = 8; d = -d; }
         if (d >= step) { v |= 4; d -= step; by += step; } if (d >= step >> 1) { v |= 2; d -= step >> 1; by += step >> 1; } if (d >= step >> 2) { v |= 1; by += step >> 2; }
         was += v & 8 ? -by : by; was = was > 32767 ? 32767 : was < -32768 ? -32768 : was; at += turns[v & 7]; at = at < 0 ? 0 : at > 88 ? 88 : at;
         if (k & 1) p[k >> 1] |= v << 4; else p[k >> 1] = v;
      }
      pk.at[c] = at;
   }
}
static void pack_more(const int16_t (*s)[2], int n)      /* n = 0: the end, fill up the last block */
{
   uint8_t o[PACK * 3]; int k = 0; if (n) { memcpy(pk.s[pk.n], s, n * 4); pk.n += n; } else if (pk.n) { memset(pk.s[pk.n], 0, (PACKED - pk.n) * 4); pk.n = PACKED; }
   while (pk.n >= PACKED) { pack(o + k); k += PACK; avi.packs++; pk.n -= PACKED; memmove(pk.s, pk.s[PACKED], pk.n * 4); } if (k) chunk(1, o, k);
}
static void sound_write(void) { uint32_t at = au.done & (LINE - 1), k = LINE - at < PER ? LINE - at : PER; static int16_t b[PER][2]; memcpy(b, au.s[at], k * 4); memcpy(b[k], au.s[0], (PER - k) * 4); memset(au.s[at], 0, k * 4); memset(au.s[0], 0, (PER - k) * 4); if (compact) pack_more((const int16_t (*)[2])b, PER); else chunk(1, b, sizeof(b)); au.done += PER; avi.samples += PER; }

static jpeg_t jp;
static int wide, high;      /* in whole blocks */
static void picture_size(int w, int h)
{
   static const int good[3] = { 60, 78, 88 }; avi.w = w; avi.h = h; wide = (w + 15) & ~15; high = (h + 15) & ~15; jpeg_start(&jp, w, h, w > 428 ? 82 : good[mode], h < 240 ? h : 1, h < 240 ? 240 : 1); if (quick) jpeg_fast_start(&jp);
   if (w > avi.big_w) { avi.big_w = w; avi.big_h = w > 428 ? 480 : 240; }      /* the shape it is shown in: few lines are drawn taller */
}
/* a sum over about 1700 places of the page: enough to see that something moved. Small changes that it misses are found by the look at everything, three times a second */
static uint32_t sample(const uint8_t *page, size_t size) { const uint32_t *w = (const uint32_t *)page; size_t n = size / 4, step = n / 1700 | 1, i; uint32_t sum = 0; for (i = 0; i < n; i += step) sum = sum * 31 + w[i]; return sum; }
static struct { int64_t look, make, sound; int made, kept; } use[2];      /* microseconds of the processor. 0 game, 1 menu */
static int64_t spent_now(void) { return now_us(CLOCK_THREAD_CPUTIME_ID); }
/* A screen of 480 lines at half the size: each point is the middle of four. Reads the screen once, and what must be compared and copied is a quarter */
static void halve_back(uint16_t *o, const uint16_t *s);
static void halve(uint16_t *o, const uint16_t *s)
{
   int x, y; for (x = 0; x < 427; x++, s += 960)
   {
      const uint32_t *a = (const uint32_t *)s, *b = (const uint32_t *)(s + 480);
      for (y = 0; y < 240; y++) { uint32_t p = a[y], q = b[y]; p = (p & q) + (((p ^ q) & 0xf7def7de) >> 1); q = p >> 16; p &= 0xffff; *o++ = (p & q) + (((p ^ q) & 0xf7de) >> 1); }
   }
}
static void halve_back(uint16_t *o, const uint16_t *s)      /* from the other end */
{
   int x, y; for (o += 427 * 240, x = 0; x < 427; x++, s += 960)
   {
      const uint32_t *a = (const uint32_t *)s, *b = (const uint32_t *)(s + 480);
      for (y = 0; y < 240; y++) { uint32_t p = a[y], q = b[y]; p = (p & q) + (((p ^ q) & 0xf7def7de) >> 1); q = p >> 16; p &= 0xffff; *--o = (p & q) + (((p ^ q) & 0xf7de) >> 1); }
   }
}
/* ---- everything the console shows over the picture (messages, bars, battery, the red dot): it stands on a layer of its own (/dev/fb1, 32 bits, 480 x 854 and on its side like the picture).
 * osd.so says where; only those places are mixed in. "turned" is the console held the other way up: both layers are upside down in the memory then, and the recording is not */
static struct { const sf_see_t *s; const uint8_t *mem; size_t size, room; int fd, tries, fits, turned; struct fb_var_screeninfo v; uint8_t *page, hit[30 * 54]; sf_see_t now; int64_t spent; int made; } over = { .fd = -1 };
static void over_open(void)
{
   int d; struct stat f; void *m; struct fb_fix_screeninfo x;
   if ((d = open(SF_SEE_FILE, O_RDONLY | O_CLOEXEC)) < 0) return; m = fstat(d, &f) || f.st_size < (off_t)sizeof(sf_see_t) ? MAP_FAILED : mmap(NULL, sizeof(sf_see_t), PROT_READ, MAP_SHARED, d, 0); close(d); if (m == MAP_FAILED) return;
   if (((sf_see_t *)m)->mark != SF_SEE_MARK) { munmap(m, sizeof(sf_see_t)); return; }
   over.s = m;
   if ((over.fd = open("/dev/fb1", O_RDWR | O_CLOEXEC)) >= 0 && !ioctl(over.fd, FBIOGET_FSCREENINFO, &x) && !ioctl(over.fd, FBIOGET_VSCREENINFO, &over.v) && over.v.bits_per_pixel == 32 && over.v.xres == 480 && over.v.yres == 854 && over.v.xres_virtual == 480 && (m = mmap(NULL, x.smem_len, PROT_READ, MAP_SHARED, over.fd, 0)) != MAP_FAILED) { over.mem = m; over.size = x.smem_len; }
   else fprintf(stderr, "[record] messages stay out: %ux%u, %u bits\n", over.v.xres, over.v.yres, over.v.bits_per_pixel);
}
static int over_there(void)      /* how many places there are now */
{
   int i; if (!over.s) { if (over.tries++ % 15 == 0) over_open(); if (!over.s) return 0; }
   over.turned = over.s->turned != 0; if (!over.mem || over.s->n <= 0) return over.now.n = 0; memcpy(&over.now, (const void *)over.s, sizeof(over.now)); if (over.now.n < 0 || over.now.n > 8) return over.now.n = 0;
   for (i = 0; i < over.now.n; i++) { int x = over.now.at[i].x, y = over.now.at[i].y, w = over.now.at[i].w, h = over.now.at[i].h; if (x < 0 || y < 0 || w <= 0 || h <= 0 || x + w > 854 || y + h > 480) return over.now.n = i; }
   return over.now.n;
}
static const uint32_t *over_page(void) { size_t at; if (ioctl(over.fd, FBIOGET_VSCREENINFO, &over.v)) return NULL; at = (size_t)over.v.yoffset * 480 * 4; return at + 480 * 854 * 4 <= over.size ? (const uint32_t *)(over.mem + at) : NULL; }
#define LAST (480 * 854 - 1)
static uint32_t over_sum(void)      /* did anything on it change? */
{
   int64_t begun = spent_now(); const uint32_t *p = over_page(); uint32_t sum = over.now.turn * 2654435761u + over.now.n; int i, x, y, back = over.turned; if (!p) return sum;
   for (i = 0; i < over.now.n; i++)
   {
      int x0 = over.now.at[i].x, y0 = over.now.at[i].y, w = over.now.at[i].w, h = over.now.at[i].h;
#ifdef __mips__
      cacheflush((char *)(p + (size_t)(back ? 854 - x0 - w : x0) * 480), (size_t)w * 480 * 4, DCACHE);      /* the drawing chip writes past the processor's cache */
#endif
      for (x = x0; x < x0 + w; x += 3) for (y = (x / 3) % 5; y < h; y += 5) { int at = x * 480 + 479 - y0 - y; sum = sum * 31 + p[back ? LAST - at : at]; }
   }
   over.spent += spent_now() - begun; return sum;
}
/* The page is sw points wide and sh lines, on its side as the layer is. Each of its points gets the middle of all points of the layer that fall on it */
static void over_mix(uint8_t *page, int sw, int sh, int deep)
{
   const uint32_t *p = over_page(); int i, a, b, k, m, back = over.turned; if (!p) return;
   for (i = 0; i < over.now.n; i++)
   {
      int lo = 480 - over.now.at[i].y - over.now.at[i].h, hi = 480 - over.now.at[i].y, x0 = over.now.at[i].x, x1 = x0 + over.now.at[i].w;
      for (b = x0 * sh / 854; b < sh && b * 854 / sh < x1; b++)
      {
         int l0 = b * 854 / sh, l1 = (b + 1) * 854 / sh; if (l1 == l0) l1++; if (l1 > 854) l1 = 854;
         for (a = lo * sw / 480; a < sw && a * 480 / sw < hi; a++)
         {
            int c0 = a * 480 / sw, c1 = (a + 1) * 480 / sw; uint32_t sa = 0, sr = 0, sg = 0, sb = 0, n; if (c1 == c0) c1++;
            for (k = l0; k < l1; k++) for (m = c0; m < c1; m++) { uint32_t c = p[back ? LAST - (k * 480 + m) : k * 480 + m], o = c >> 24; if (!o) continue; sa += o; sr += o * (c >> 16 & 255); sg += o * (c >> 8 & 255); sb += o * (c & 255); }
            if (!sa) continue; n = 255u * (l1 - l0) * (c1 - c0);
            if (deep) { uint32_t *d = (uint32_t *)page + b * sw + a, r = *d >> 16 & 255, g = *d >> 8 & 255, u = *d & 255; r = (r * (n - sa) + sr) / n; g = (g * (n - sa) + sg) / n; u = (u * (n - sa) + sb) / n; *d = 0xff000000u | r << 16 | g << 8 | u; }
            else { uint16_t *d = (uint16_t *)page + b * sw + a; uint32_t r = (*d >> 11) * 255 / 31, g = (*d >> 5 & 63) * 255 / 63, u = (*d & 31) * 255 / 31; r = (r * (n - sa) + sr) / n; g = (g * (n - sa) + sg) / n; u = (u * (n - sa) + sb) / n; *d = r >> 3 << 11 | g >> 2 << 5 | u >> 3; }
         }
      }
   }
}
static uint8_t *over_room(size_t size) { if (over.room < size) { free(over.page); over.page = malloc(size); over.room = over.page ? size : 0; } return over.page; }
/* Only the blocks under something are copied, so that the rest is still read where it is */
static void over_blocks(const uint8_t *page, int deep, const int *xm, const int *ym)
{
   int i, bx, by, k; memset(over.hit, 0, sizeof(over.hit));
   for (i = 0; i < over.now.n; i++)
   {
      int x0 = over.now.at[i].x * avi.w / 854 - 2, x1 = (over.now.at[i].x + over.now.at[i].w) * avi.w / 854 + 2, y0 = over.now.at[i].y * avi.h / 480 - 2, y1 = (over.now.at[i].y + over.now.at[i].h) * avi.h / 480 + 2;
      if (x0 < 0) x0 = 0; if (y0 < 0) y0 = 0; if (x1 >= avi.w) x1 = avi.w - 1; if (y1 >= avi.h) y1 = avi.h - 1;
      for (by = y0 >> 4; by <= y1 >> 4; by++) for (bx = x0 >> 4; bx <= x1 >> 4; bx++)
      {
         const int *x = xm + bx * 16, *y = ym + by * 16; int size = deep ? 4 : 2, was = -1; if (over.hit[by * 54 + bx]) continue; over.hit[by * 54 + bx] = 1;
         for (k = 0; k < 16; k++) if (x[k] != was) { size_t at = (size_t)(x[k] + y[15]) * size; was = x[k]; memcpy(over.page + at, page + at, (y[0] - y[15] + 1) * size); }
      }
   }
}
static void upright(uint8_t *o, const uint8_t *s, size_t size, int deep)
{
   size_t i, n = size / 4; const uint32_t *a = (const uint32_t *)s + n; uint32_t *d = (uint32_t *)o; if (deep) for (i = 0; i < n; i++) d[i] = *--a; else for (i = 0; i < n; i++) { uint32_t v = *--a; d[i] = v << 16 | v >> 16; }
}
int main(int argc, char **argv)
{
   struct fb_var_screeninfo v; struct fb_fix_screeninfo x; struct statvfs fs; struct sigaction a; uint8_t h[HEAD], *mem, *copy = NULL, *out, *before; const uint8_t *page = NULL; int fb, i, menu, changes = 0, *xm, *ym, code = 0, was_w = 0, was_h = 0, was_deep = 0, same = 0, left = 0; uint32_t limit = MAX_FILE, last = 0, was_at = 0, was_sum = 0, looked = 0; int before_n = 0, pdeep = 0; int64_t t0, next = 0, cost = 0, spent = 0, u; sigset_t sigs;
   if (argc < 3) return 1;
   if (argc < 4 || strcmp(argv[3], "plain")) quick_find(); if (argc < 4) trial = quick ? 5 : 0;      /* a third word is for tests: plain or fast, whatever is quicker */
   settings(); menu = !strcmp(argv[2], "menu"); if (menu && mode == 2) picture_size(854, 480); else picture_size(428, 240); avi.first_w = avi.w; avi.first_h = avi.h; if (setpriority(PRIO_PROCESS, 0, 5)) {}
   memset(&a, 0, sizeof(a)); a.sa_handler = on_signal; sigaction(SIGTERM, &a, NULL); sigaction(SIGINT, &a, NULL); sigaction(SIGUSR1, &a, NULL); sigaction(SIGUSR2, &a, NULL); signal(SIGHUP, SIG_IGN); signal(SIGPIPE, SIG_IGN);
   if ((fb = open("/dev/fb0", O_RDWR | O_CLOEXEC)) < 0 || ioctl(fb, FBIOGET_FSCREENINFO, &x) || (mem = mmap(NULL, x.smem_len, PROT_READ, MAP_SHARED, fb, 0)) == MAP_FAILED) { fprintf(stderr, "[record] no screen: %s\n", strerror(errno)); return 2; }
   xm = malloc(864 * sizeof(int)); ym = malloc(480 * sizeof(int)); out = malloc(854 * 480 * 3 + 4096); before = malloc(854 * 480 * 3 + 4096); copy = malloc(427 * 480); if (!xm || !ym || !out || !before || !copy) return 2;
   st.path = argv[1]; if ((st.fd = open(argv[1], O_WRONLY | O_CREAT | O_EXCL | O_CLOEXEC, 0666)) < 0) { fprintf(stderr, "[record] %s: %s\n", argv[1], strerror(errno)); return 3; }
   if (!fstatvfs(st.fd, &fs)) { uint64_t s = (uint64_t)fs.f_bavail * fs.f_frsize; s = s > KEEP_FREE ? s - KEEP_FREE : 0; if (s < limit) limit = (uint32_t)s; }
   if (limit < 20000000u) { close(st.fd); unlink(argv[1]); fprintf(stderr, "[record] the card is too full\n"); return 3; }
   sigfillset(&sigs); pthread_sigmask(SIG_BLOCK, &sigs, NULL); i = pthread_create(&writer_id, NULL, writer, NULL); pthread_sigmask(SIG_UNBLOCK, &sigs, NULL); if (i) { close(st.fd); unlink(argv[1]); return 2; }
   if (avi.w == 428 && !ioctl(fb, FBIOGET_VSCREENINFO, &v) && v.xres >= 96 && v.xres < 180) { picture_size(428, v.xres); avi.first_h = avi.h; }      /* the head must be right for a recording that ends with the power */
   header(h, 0x7ffffff0, 0x7ffff000); give(h, HEAD); avi.size = HEAD;
   if ((au.t = sf_tap_map())) { au.mark = au.t->marks; au.t->on = 1; }
   t0 = now_us(CLOCK_MONOTONIC);
   while (!stop)
   {
      int64_t t = now_us(CLOCK_MONOTONIC), slot = (t - t0) * FPS / 1000000, c; int n = 0, deep, worked = 0; uint32_t at; size_t size;
      if (slot < avi.frames || t < next) { int64_t due = t0 + ((int64_t)avi.frames * 1000000 + FPS - 1) / FPS, z = (due > next ? due : next) - t; usleep(z < 1000 ? 1000 : z > 30000 ? 30000 : z); continue; }
      if (place) { int to = place == 1; place = 0; if (to != menu) { menu = to; was_w = 0; same = 0; cost = next = 0; } }
      u = spent_now(); sound_take(t0);
      while (avi.frames < slot) { if (avi.frames >= LAG) sound_write(); chunk(0, NULL, 0); avi.frames++; }      /* no time for these: the one before stays */
      if (avi.frames >= LAG) sound_write();
      c = spent_now(); use[menu].sound += c - u;
      if (!ioctl(fb, FBIOGET_VSCREENINFO, &v) && (v.bits_per_pixel == 16 || v.bits_per_pixel == 32) && v.xres && v.yres && v.xres <= 1920 && v.yres <= 1920 && v.xres == v.xres_virtual)
      {
         int large = menu && mode == 2, high_ = !large && v.xres >= 96 && v.xres < 180 ? (int)v.xres : large ? 480 : 240, half; if (avi.h != high_) { picture_size(large ? 854 : 428, high_); was_w = 0; same = 0; if (avi.pictures) changes++; }
         deep = v.bits_per_pixel == 32; at = v.yoffset * v.xres * (deep ? 4 : 2); size = (size_t)v.xres * v.yres * (deep ? 4 : 2); half = !large && !deep && v.xres == 480 && v.yres == 854; i = v.xres == (unsigned)was_w && v.yres == (unsigned)was_h && deep == was_deep;
         if (at + size <= x.smem_len && !(i && same > 10 && at == was_at && over.now.n <= over.now.dot && avi.frames % 5 && avi.frames - last < FPS * 3) && waiting() + avi.w * avi.h < RING - (1u << 20))
         {
            int above = over_there();
            if (!i) { int k; int sw, sh; was_w = v.xres; was_h = v.yres; was_deep = deep; sw = half ? 240 : was_w; sh = half ? 427 : was_h; for (k = 0; k < wide; k++) { int q = k < avi.w ? k : avi.w - 1; xm[k] = (2 * q + 1) * sh / (2 * avi.w) * sw; } for (k = 0; k < high; k++) { int q = k < avi.h ? k : avi.h - 1; ym[k] = sw - 1 - (2 * q + 1) * sw / (2 * avi.h); } }
            /* The page is read where it is: programs draw on another one and come back to it two pictures later. Same page and same sum: nothing new */
            uint32_t sum = sample(mem + at, size) + (above ? over_sum() : 0); int again = i && avi.pictures && at == was_at && sum == was_sum && avi.frames - looked < FPS / 3; was_at = at; was_sum = sum;
            if (again) same++;
            else
            {
               uint8_t *y = out; u = spent_now(); use[menu].look += u - c; looked = avi.frames; page = mem + at; if (half) { (over.turned ? halve_back : halve)((uint16_t *)copy, (const uint16_t *)page); page = copy; }
               else if (over.turned && over_room(size)) { upright(over.page, page, size, deep); page = over.page; }
               jp.hit = NULL;
               if (above)
               {
                  int64_t a = spent_now(); if (page == mem + at && over_room(size)) { over_blocks(page, deep, xm, ym); jp.hit = over.hit; jp.other = over.page; }
                  if (half) over_mix(copy, 240, 427, 0); else if (over.page) over_mix(over.page, was_w, was_h, deep);
                  over.spent += spent_now() - a; over.made++;
               }
               out = before; before = y; if (trial && !deep)
               {
                  int k; for (k = 0; k < 2; k++) { int fast = (trial ^ k) & 1; int64_t a = spent_now(); n = fast ? jpeg_fast(&jp, out, (const uint16_t *)page, xm, ym) : jpeg_make(&jp, out, page, 0, xm, ym); if (trial < 5) took[fast] += spent_now() - a; }      /* in turns: the first one has to fetch the page. The very first picture only warms up */
                  trial--;
                  if (!trial) quick = took[1] < took[0];
               }
               else n = quick && !deep ? jpeg_fast(&jp, out, (const uint16_t *)page, xm, ym) : jpeg_make(&jp, out, page, deep, xm, ym);
               worked = 1; use[menu].make += spent_now() - u; use[menu].made++; pdeep = deep;
               if (i && n == before_n && avi.pictures && avi.frames - last < FPS * 3 && !memcmp(out, before, n)) { n = 0; same++; }      /* drawn again, but the same */
               else { before_n = n; same = 0; use[menu].kept++; if (n > (int)avi.largest) avi.largest = n; last = avi.frames; if (!avi.pictures++) { avi.first_w = avi.w; avi.first_h = avi.h; } }
            }
         }
         else if (waiting() + avi.w * avi.h >= RING - (1u << 20)) left++;
      }
      chunk(0, out, n); avi.frames++; c = spent_now() - c; spent += c;
      if (worked) { cost = cost ? cost + (c - cost) / 8 : c; next = t + cost * (menu ? 2 : mode == 2 ? 4 : mode ? 6 : 7) - 3000; if (mode < 2 && next < t + (mode ? 39000 : 64000)) next = t + (mode ? 39000 : 64000); }      /* never more than about half of the processor in the menu, a quarter in a game. Balanced: a sixth, and 25 pictures a second; Smooth game: a seventh, and 15 */
      if (st.failed) { code = 4; break; }
      if (avi.size + avi.n * 16 + (1u << 20) > limit) { code = limit < MAX_FILE ? 6 : 7; break; }
   }
   { double s = (now_us(CLOCK_MONOTONIC) - t0) / 1e6; usleep(LAG * 1000000 / FPS / 2); sound_take(t0); while (avi.samples < avi.frames * PER) sound_write(); if (compact) pack_more(NULL, 0); if (au.t) au.t->on = 0; if (!avi.pictures) { finish(); unlink(argv[1]); return 2; }
     if (!finish()) code = 4; sync();      /* the card's own lists too: the power switch may come next */
     fprintf(stderr, "[record] mode %d, %s sound, %dx%d, %d changes of size, %.1f s, %u pictures (%.1f a second), %.1f KB each, processor %.1f ms each and %.0f%% in all, %.1f MB, card %.1f MB/s, %d left out for the card; sound moved %d times, lost %d; ends with %d\n", mode, compact ? "compact" : "plain", avi.big_w, avi.big_h, changes, s, avi.pictures, avi.pictures / s, avi.pictures ? ((double)avi.size - avi.sound) / 1024 / avi.pictures : 0, spent / 1e3 / avi.pictures, spent / 1e4 / s, avi.size / 1e6, st.busy ? (double)avi.size / st.busy : 0, left, au.moved, au.lost, code); }
   for (i = 0; i < 2; i++) if (use[i].made) fprintf(stderr, "[record] in the %s: %d pictures made, %d kept; each: looking %.2f ms, compressing %.2f ms, sound %.2f ms\n", i ? "menu" : "game", use[i].made, use[i].kept, use[i].look / 1e3 / use[i].made, use[i].make / 1e3 / use[i].made, use[i].sound / 1e3 / use[i].made);
   if (over.made) fprintf(stderr, "[record] messages in %d pictures, %.2f ms each\n", over.made, over.spent / 1e3 / over.made);
   { struct rusage r; int64_t a = 0, b = 0; int k, times = avi.w > 428 ? 2 : 5; getrusage(RUSAGE_SELF, &r); fprintf(stderr, "[record] processor for everything: %.1f s; special instructions: %s (trial: %.2f ms without, %.2f with)", r.ru_utime.tv_sec + r.ru_stime.tv_sec + (r.ru_utime.tv_usec + r.ru_stime.tv_usec) / 1e6, quick ? "yes" : "no", took[0] / 4e3, took[1] / 4e3);
     if (quick && page && was_w && !pdeep) { for (k = 0; k < times; k++) { u = spent_now(); jpeg_make(&jp, out, page, 0, xm, ym); a += spent_now() - u; u = spent_now(); jpeg_fast(&jp, out, (const uint16_t *)page, xm, ym); b += spent_now() - u; } fprintf(stderr, "; the last picture (%dx%d): %.2f ms without them, %.2f with", avi.w, avi.h, a / 1e3 / times, b / 1e3 / times); } fputc('\n', stderr); }
   return code;
}
