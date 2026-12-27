/* record.c : records the screen and the sound of the whole console into an AVI file that PCs play as it is (Motion JPEG and plain sound).
 *   record FILE.avi menu|game      until SIGTERM. menu: 854 x 480, game: 428 x 240, which is what games draw
 * SIGUSR1: now in the menu, SIGUSR2: now in a game. The same file goes on with pictures of the other size; its head names the first (players take a first picture of half the height for half of an interlaced one), and the largest in the unused part, for our own player
 * osd.so starts it (hold R2 + Start). It reads the picture that is on show and the copy of the sound left in sf3000_tap.h, and always gives way to the game: when there is no time, pictures are left out.
 * Ends with 0 saved, 2 no screen, 3 cannot write there, 4 writing failed on the way, 6 saved because the card is full, 7 saved because the file is full. */
#define _GNU_SOURCE
#include <errno.h>
#include <pthread.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <sys/ioctl.h>
#include <sys/resource.h>
#include <sys/statvfs.h>
#include <time.h>
#include <linux/fb.h>
#include "jpeg.h"
#include "../files/audio/drivers/sf3000_tap.h"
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

/* ---- the file */
typedef struct { uint32_t at, size; } entry_t;      /* top bit: sound */
static struct { int w, h, first_w, first_h, big_w, big_h, n, room; uint32_t size, frames, pictures, samples, largest; entry_t *e; } avi;
static uint8_t *u32(uint8_t *p, uint32_t v) { p[0] = v; p[1] = v >> 8; p[2] = v >> 16; p[3] = v >> 24; return p + 4; }
static uint8_t *u16(uint8_t *p, unsigned v) { p[0] = v; p[1] = v >> 8; return p + 2; }
static uint8_t *tag(uint8_t *p, const char *t, uint32_t v) { memcpy(p, t, 4); return u32(p + 4, v); }
static void chunk(int sound, const void *d, uint32_t n)
{
   uint8_t h[8]; if (avi.n == avi.room) { int m = avi.room ? avi.room * 2 : 8192; entry_t *e = realloc(avi.e, m * sizeof(*e)); if (e) { avi.e = e; avi.room = m; } }
   if (avi.n < avi.room) { avi.e[avi.n].at = avi.size; avi.e[avi.n++].size = n | (sound ? 0x80000000u : 0); }
   tag(h, sound ? "01wb" : "00dc", n); give(h, 8); if (n) give(d, n); if (n & 1) give("", 1); avi.size += 8 + n + (n & 1);
}
static void header(uint8_t *h, uint32_t riff, uint32_t movi)      /* written with guesses at the start and with the real sizes at the end */
{
   uint8_t *p = h, *hdrl, *strl; memset(h, 0, HEAD);
   p = tag(p, "RIFF", riff); memcpy(p, "AVI ", 4); p += 4; hdrl = p; p = tag(p, "LIST", 0); memcpy(p, "hdrl", 4); p += 4;
   p = tag(p, "avih", 56); p = u32(p, 1000000 / FPS); p += 8; p = u32(p, 0x110); p = u32(p, avi.frames); p = u32(p, 0); p = u32(p, 2); p = u32(p, avi.largest); p = u32(p, avi.first_w); p = u32(p, avi.first_h); p += 16;
   strl = p; p = tag(p, "LIST", 0); memcpy(p, "strl", 4); p += 4; p = tag(p, "strh", 56); memcpy(p, "vidsMJPG", 8); p += 20;
   p = u32(p, 1); p = u32(p, FPS); p = u32(p, 0); p = u32(p, avi.frames); p = u32(p, avi.largest); p = u32(p, 0xffffffff); p = u32(p, 0); p = u32(p, 0); p = u16(p, avi.first_w); p = u16(p, avi.first_h);
   p = tag(p, "strf", 40); p = u32(p, 40); p = u32(p, avi.first_w); p = u32(p, avi.first_h); p = u16(p, 1); p = u16(p, 24); memcpy(p, "MJPG", 4); p += 4; p = u32(p, 854 * 480 * 3); p += 16; u32(strl + 4, p - strl - 8);
   strl = p; p = tag(p, "LIST", 0); memcpy(p, "strl", 4); p += 4; p = tag(p, "strh", 56); memcpy(p, "auds", 4); p += 20;
   p = u32(p, 4); p = u32(p, 48000 * 4); p = u32(p, 0); p = u32(p, avi.samples); p = u32(p, 48000 * 4); p = u32(p, 0xffffffff); p = u32(p, 4); p += 8;
   p = tag(p, "strf", 18); p = u16(p, 1); p = u16(p, 2); p = u32(p, 48000); p = u32(p, 48000 * 4); p = u16(p, 4); p = u16(p, 16); p = u16(p, 0); u32(strl + 4, p - strl - 8); u32(hdrl + 4, p - hdrl - 8);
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
static void sound_write(void) { uint32_t at = au.done & (LINE - 1), k = LINE - at < PER ? LINE - at : PER; static int16_t b[PER][2]; memcpy(b, au.s[at], k * 4); memcpy(b[k], au.s[0], (PER - k) * 4); memset(au.s[at], 0, k * 4); memset(au.s[0], 0, (PER - k) * 4); chunk(1, b, sizeof(b)); au.done += PER; avi.samples += PER; }

static jpeg_t jp;
static int wide, high;      /* in whole blocks */
static void picture_size(int menu)
{
   avi.w = menu ? 854 : 428; avi.h = menu ? 480 : 240; wide = (avi.w + 15) & ~15; high = (avi.h + 15) & ~15; jpeg_start(&jp, avi.w, avi.h, menu ? 82 : 86);
   if (!avi.first_w) { avi.first_w = avi.w; avi.first_h = avi.h; }
   if (avi.w > avi.big_w) { avi.big_w = avi.w; avi.big_h = avi.h; }
}
int main(int argc, char **argv)
{
   struct fb_var_screeninfo v; struct fb_fix_screeninfo x; struct statvfs fs; struct sigaction a; uint8_t h[HEAD], *mem, *had = NULL, *copy = NULL, *out; int fb, i, menu, changes = 0, *xm, *ym, code = 0, was_w = 0, was_h = 0, was_deep = 0, same = 0, left = 0; uint32_t limit = MAX_FILE, last = 0, was_at = 0; int64_t t0, next = 0, cost = 0, spent = 0; size_t room = 0; sigset_t sigs;
   if (argc < 3) return 1;
   menu = !strcmp(argv[2], "menu"); picture_size(menu); if (setpriority(PRIO_PROCESS, 0, 5)) {}
   memset(&a, 0, sizeof(a)); a.sa_handler = on_signal; sigaction(SIGTERM, &a, NULL); sigaction(SIGINT, &a, NULL); sigaction(SIGUSR1, &a, NULL); sigaction(SIGUSR2, &a, NULL); signal(SIGHUP, SIG_IGN); signal(SIGPIPE, SIG_IGN);
   if ((fb = open("/dev/fb0", O_RDWR | O_CLOEXEC)) < 0 || ioctl(fb, FBIOGET_FSCREENINFO, &x) || (mem = mmap(NULL, x.smem_len, PROT_READ, MAP_SHARED, fb, 0)) == MAP_FAILED) { fprintf(stderr, "[record] no screen: %s\n", strerror(errno)); return 2; }
   xm = malloc(864 * sizeof(int)); ym = malloc(480 * sizeof(int)); out = malloc(854 * 480 * 3 + 4096); if (!xm || !ym || !out) return 2;
   st.path = argv[1]; if ((st.fd = open(argv[1], O_WRONLY | O_CREAT | O_EXCL | O_CLOEXEC, 0666)) < 0) { fprintf(stderr, "[record] %s: %s\n", argv[1], strerror(errno)); return 3; }
   if (!fstatvfs(st.fd, &fs)) { uint64_t s = (uint64_t)fs.f_bavail * fs.f_frsize; s = s > KEEP_FREE ? s - KEEP_FREE : 0; if (s < limit) limit = (uint32_t)s; }
   if (limit < 20000000u) { close(st.fd); unlink(argv[1]); fprintf(stderr, "[record] the card is too full\n"); return 3; }
   sigfillset(&sigs); pthread_sigmask(SIG_BLOCK, &sigs, NULL); i = pthread_create(&writer_id, NULL, writer, NULL); pthread_sigmask(SIG_UNBLOCK, &sigs, NULL); if (i) { close(st.fd); unlink(argv[1]); return 2; }
   header(h, 0x7ffffff0, 0x7ffff000); give(h, HEAD); avi.size = HEAD;
   if ((au.t = sf_tap_map())) { au.mark = au.t->marks; au.t->on = 1; }
   t0 = now_us(CLOCK_MONOTONIC);
   while (!stop)
   {
      int64_t t = now_us(CLOCK_MONOTONIC), slot = (t - t0) * FPS / 1000000, c; int n = 0, deep; uint32_t at; size_t size;
      if (slot < avi.frames || t < next) { int64_t due = t0 + ((int64_t)avi.frames * 1000000 + FPS - 1) / FPS, z = (due > next ? due : next) - t; usleep(z < 1000 ? 1000 : z > 30000 ? 30000 : z); continue; }
      if (place) { int to = place == 1; place = 0; if (to != menu) { picture_size(menu = to); was_w = 0; same = 0; cost = next = 0; changes++; } }
      sound_take(t0);
      while (avi.frames < slot) { if (avi.frames >= LAG) sound_write(); chunk(0, NULL, 0); avi.frames++; }      /* no time for these: the one before stays */
      if (avi.frames >= LAG) sound_write();
      c = now_us(CLOCK_THREAD_CPUTIME_ID);
      if (!ioctl(fb, FBIOGET_VSCREENINFO, &v) && (v.bits_per_pixel == 16 || v.bits_per_pixel == 32) && v.xres && v.yres && v.xres <= 1920 && v.yres <= 1920 && v.xres == v.xres_virtual)
      {
         deep = v.bits_per_pixel == 32; at = v.yoffset * v.xres * (deep ? 4 : 2); size = (size_t)v.xres * v.yres * (deep ? 4 : 2); i = v.xres == (unsigned)was_w && v.yres == (unsigned)was_h && deep == was_deep;
         if (at + size <= x.smem_len && !(i && same > 10 && at == was_at && avi.frames % 5 && avi.frames - last < FPS * 3) && waiting() + avi.w * avi.h < RING - (1u << 20))
         {
            if (size > room) { free(had); free(copy); had = malloc(size); copy = malloc(size); room = size; i = 0; if (!had || !copy) { code = 2; break; } }
            if (!i) { int k; was_w = v.xres; was_h = v.yres; was_deep = deep; for (k = 0; k < wide; k++) { int q = k < avi.w ? k : avi.w - 1; xm[k] = (2 * q + 1) * was_h / (2 * avi.w) * was_w; } for (k = 0; k < high; k++) { int q = k < avi.h ? k : avi.h - 1; ym[k] = was_w - 1 - (2 * q + 1) * was_w / (2 * avi.h); } }
            memcpy(copy, mem + at, size); was_at = at;
            if (i && avi.pictures && avi.frames - last < FPS * 3 && !memcmp(copy, had, size)) same++;
            else { uint8_t *y = had; had = copy; copy = y; same = 0; n = jpeg_make(&jp, out, had, deep, xm, ym); if (n > (int)avi.largest) avi.largest = n; last = avi.frames; avi.pictures++; }
         }
         else if (waiting() + avi.w * avi.h >= RING - (1u << 20)) left++;
      }
      chunk(0, out, n); avi.frames++; c = now_us(CLOCK_THREAD_CPUTIME_ID) - c; spent += c;
      if (n) { cost = cost ? cost + (c - cost) / 8 : c; next = t + cost * (menu ? 2 : 4) - 3000; }      /* never more than about half of the processor in the menu, a quarter in a game */
      if (st.failed) { code = 4; break; }
      if (avi.size + avi.n * 16 + (1u << 20) > limit) { code = limit < MAX_FILE ? 6 : 7; break; }
   }
   { double s = (now_us(CLOCK_MONOTONIC) - t0) / 1e6; usleep(LAG * 1000000 / FPS / 2); sound_take(t0); while (avi.samples < avi.frames * PER) sound_write(); if (au.t) au.t->on = 0; if (!avi.pictures) { finish(); unlink(argv[1]); return 2; }
     if (!finish()) code = 4; sync();      /* the card's own lists too: the power switch may come next */
     fprintf(stderr, "[record] %dx%d, %d changes of size, %.1f s, %u pictures (%.1f a second), %.1f KB each, processor %.1f ms each and %.0f%% in all, %.1f MB, card %.1f MB/s, %d left out for the card; sound moved %d times, lost %d; ends with %d\n", avi.big_w, avi.big_h, changes, s, avi.pictures, avi.pictures / s, avi.pictures ? (avi.size - avi.samples * 4.) / 1024 / avi.pictures : 0, spent / 1e3 / avi.pictures, spent / 1e4 / s, avi.size / 1e6, st.busy ? (double)avi.size / st.busy : 0, left, au.moved, au.lost, code); }
   return code;
}
