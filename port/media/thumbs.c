/* thumbs.c : small copies of pictures, kept on the card, and one worker thread that does all the slow reading, so that the screen never waits.
 *   menu/thumbs-KIND.bin   a table of 4096 lines, then one small picture (188 x 106, ready for the screen) for each line in use
 *   menu/small/KEY.jpg     a copy of about 1500 x 1000 of photos that are too large to open quickly
 * A key is made from the file's name, size and date: a changed file gets a new copy, and the place of a deleted one is used again. */
#include <semaphore.h>
#include <sys/resource.h>
#include <sys/statvfs.h>
#include <sys/syscall.h>
#define TW 188
#define TH 106
#define TSIZE (TW * TH * 2)
#define TLINES 4096
#define TDATA (128 << 10)
#define TSTEP (40 << 10)
#define SMALL MINE "small"
#define BIG_WANT 1300000
#define BIG_FILE 3000000.      /* points; larger photos get a copy */
typedef struct { uint64_t key; uint32_t sum; float len; uint16_t w, h; uint32_t spare; } tline_t;
static struct { int fd; tline_t *line; uint8_t used[TLINES]; } th = { .fd = -1 };
static uint64_t key_of(const file_t *f) { uint64_t k = 0xcbf29ce484222325ull; const char *s = f->path; while (*s) k = (k ^ (uint8_t)*s++) * 0x100000001b3ull; k = (k ^ f->size) * 0x100000001b3ull; k = (k ^ (uint32_t)f->when) * 0x100000001b3ull; return k ? k : 1; }
static int by_key(const void *a, const void *b) { uint64_t x = *(const uint64_t *)a, y = *(const uint64_t *)b; return x < y ? -1 : x > y; }
static void small_name(char *b, uint64_t key) { sprintf(b, SMALL "/%08x%08x.jpg", (unsigned)(key >> 32), (unsigned)key); }
static uint32_t sum_of(const uint16_t *p) { uint32_t s = 1; int i; for (i = 0; i < TW * TH; i++) s = s * 31 + p[i]; return s; }
static void thumbs_open(const char *kind)
{
   char p[120]; uint64_t *k; int i, n; snprintf(p, sizeof(p), MINE "thumbs-%s.bin", kind); if (!th.line && !(th.line = calloc(TLINES, sizeof(tline_t)))) return;
   if ((th.fd = open(p, O_RDWR | O_CREAT | O_CLOEXEC, 0666)) < 0) { fprintf(stderr, "[media] no place for small pictures: %s\n", strerror(errno)); return; }
   if (pread(th.fd, th.line, TLINES * sizeof(tline_t), 0) < 0) {}
   if (!(k = malloc((list.n + 1) * sizeof(*k)))) return; for (i = 0; i < list.n; i++) k[i] = key_of(&list.f[i]); qsort(k, list.n, sizeof(*k), by_key);
   for (n = i = 0; i < TLINES; i++) n += th.used[i] = th.line[i].key && bsearch(&th.line[i].key, k, list.n, sizeof(*k), by_key);
   if (!strcmp(kind, "photos"))      /* copies of photos that are gone */
   {
      DIR *d; struct dirent *e; mkdir(SMALL, 0777);
      if ((d = opendir(SMALL))) { while ((e = readdir(d))) { unsigned a, b; uint64_t v; char q[80]; if (strlen(e->d_name) != 20 || sscanf(e->d_name, "%8x%8x.jpg", &a, &b) != 2) continue; v = (uint64_t)a << 32 | b; small_name(q, v); if (!strcmp(q + sizeof(SMALL), e->d_name) && !bsearch(&v, k, list.n, sizeof(*k), by_key)) unlink(q); } closedir(d); }
   }
   free(k); fprintf(stderr, "[media] %d of %d small pictures ready\n", n, list.n);
}
static int thumb_line(uint64_t key) { int i; for (i = 0; th.line && i < TLINES; i++) if (th.used[i] && th.line[i].key == key) return i; return -1; }

/* ---- the ones in memory */
#define SMALLS 48
typedef struct { uint64_t key; uint16_t *px; float len; int w, h, bad; uint32_t used; } small_t;
static small_t small[SMALLS]; static uint32_t small_clock;
static small_t *small_have(uint64_t key) { int i; for (i = 0; i < SMALLS; i++) if (small[i].key == key) { small[i].used = ++small_clock; return &small[i]; } return NULL; }
static small_t *small_new(uint64_t key) { int i, b = 0; for (i = 1; i < SMALLS; i++) if (small[i].used < small[b].used) b = i; small[b].key = key; small[b].bad = 1; small[b].used = ++small_clock; if (!small[b].px && !(small[b].px = malloc(TSIZE))) small[b].key = 0; return &small[b]; }
static small_t *small_get(uint64_t key)      /* from memory, or from the card's store; NULL = has to be made */
{
   small_t *s = small_have(key); int i; if (s) return s; if ((i = thumb_line(key)) < 0) return NULL;
   s = small_new(key); if (!s->key) return NULL; if (pread(th.fd, s->px, TSIZE, TDATA + (off_t)i * TSTEP) != TSIZE || sum_of(s->px) != th.line[i].sum) { s->key = 0; s->used = 0; th.used[i] = 0; return NULL; }
   s->bad = 0; s->len = th.line[i].len; s->w = th.line[i].w; s->h = th.line[i].h; return s;
}

/* ---- the worker */
enum { J_NONE, J_SMALL, J_FULL, J_COPY };
static struct
{
   pthread_t t; sem_t go; int up; volatile int what, done, quit; uint64_t key; char path[900]; int film, copy;      /* the order */
   int ok, w, h, line; float len; uint16_t px[TW * TH]; side_t big, fit;      /* the answer */
} job;
static void thumb_make(const pic_t *p, uint16_t *to)      /* fills the small picture, cutting off what sticks out */
{
   float k = (float)TW / p->w, sw, sh; int x, y; if (p->h * k < TH) k = (float)TH / p->h; sw = TW / k; sh = TH / k;
   for (y = 0; y < TH; y++) for (x = 0; x < TW; x++)
   {
      int x0 = (int)((p->w - sw) / 2 + x / k), y0 = (int)((p->h - sh) / 2 + y / k), x1 = (int)(x0 + 1 / k), y1 = (int)(y0 + 1 / k), i, j, n = 0, a = 0, b = 0, c = 0; if (x0 < 0) x0 = 0; if (y0 < 0) y0 = 0; if (x0 >= p->w) x0 = p->w - 1; if (y0 >= p->h) y0 = p->h - 1; if (x1 <= x0) x1 = x0 + 1; if (y1 <= y0) y1 = y0 + 1; if (x1 > p->w) x1 = p->w; if (y1 > p->h) y1 = p->h;
      for (j = y0; j < y1; j++) for (i = x0; i < x1; i++) { const uint8_t *s = p->px + ((size_t)j * p->w + i) * 3; a += s[0]; b += s[1]; c += s[2]; n++; }
      to[x * TH + TH - 1 - y] = dither(a / n, b / n, c / n, x, y);
   }
}
static void thumb_keep(void)
{
   tline_t l; int i = job.line; memset(&l, 0, sizeof(l)); if (th.fd < 0 || i < 0) return; l.key = job.key; l.sum = sum_of(job.px); l.len = job.len; l.w = job.w; l.h = job.h;
   if (pwrite(th.fd, job.px, TSIZE, TDATA + (off_t)i * TSTEP) == TSIZE && pwrite(th.fd, &l, sizeof(l), (off_t)i * sizeof(l)) == sizeof(l)) th.line[i] = l; else job.line = -1;
}
static void size_of(const char *path, int *w, int *h)      /* the picture's own size, from the start of the file */
{
   static uint8_t b[65536]; int d = open(path, O_RDONLY), n, i = 2, k; *w = *h = 0; if (d < 0) return; n = read(d, b, sizeof(b)); if (n < 24) { close(d); return; }
   if (b[0] == 0xff && b[1] == 0xd8)
   {
      off_t at = 2; while (pread(d, b, 10, at) == 10 && b[0] == 0xff) { int m = b[1]; if (m == 0xff) { at++; continue; } if (m >= 0xc0 && m <= 0xcf && m != 0xc4 && m != 0xc8 && m != 0xcc) { *h = b[5] << 8 | b[6]; *w = b[7] << 8 | b[8]; break; } if (m == 0xda) break; at += 2 + (b[2] << 8 | b[3]); }
   }
   else if (!stbi_info_from_memory(b, n, w, h, &k)) *w = *h = 0;
   (void)i; close(d);
}
static void job_do(void)
{
   pic_t p; char c[80]; int copy = 0, from_copy = 0; double len = 0; uint32_t t = now_ms(); memset(&p, 0, sizeof(p)); small_name(c, job.key); job.ok = job.w = job.h = 0; job.len = 0;
   if (!job.film) size_of(job.path, &job.w, &job.h);
   if (job.copy && (double)job.w * job.h > BIG_FILE) { if (!access(c, R_OK)) from_copy = 1; else copy = 1; }
   if (job.what == J_COPY && !copy) { job.ok = 1; job.done = 1; return; }
   if (job.film) job.ok = avi_still(job.path, &p, &len); else job.ok = (from_copy && pic_open(&p, c, BIG_WANT, 0)) || pic_open(&p, job.path, job.what == J_SMALL ? TW * TH : BIG_WANT, job.what == J_SMALL);
   if (pic_stop) { pic_free(&p); job.ok = -1; job.done = 1; return; }
   if (job.ok && job.what == J_SMALL) { job.len = (float)len; if (!job.w) { job.w = p.w; job.h = p.h; } thumb_make(&p, job.px); pic_free(&p); thumb_keep(); job.done = 1; return; }
   if (job.ok && job.what == J_FULL)
   {
      int fw, fh, w = p.w, h = p.h; pic_fit(&p, W, H, &fw, &fh); if ((double)w * h > 2.6e6) { float k = sqrtf(2.0e6f / ((float)w * h)); w = (int)(w * k); h = (int)(h * k); if (w < 1) w = 1; if (h < 1) h = 1; }
      job.ok = side_from(&job.big, &p, w, h); if (job.ok && p.w > fw * 1.15f) side_from(&job.fit, &p, fw, fh);
      fprintf(stderr, "[media] %s: %d x %d%s, shown at %d x %d after %u ms\n", base_name(job.path), job.w, job.h, from_copy ? " (copy)" : "", w, h, now_ms() - t);
   }
   job.done = 1;      /* the answer can be shown; the copy for next time follows */
   if (job.ok && copy) { struct statvfs v; char n[90]; snprintf(n, sizeof(n), "%s.new", c); if (!statvfs(MINE, &v) && (double)v.f_bavail * v.f_frsize > 4e8 && jpeg_save(&p, n) && rename(n, c)) unlink(n); }
   pic_free(&p);
}
static void *job_loop(void *x)
{
   (void)x; setpriority(PRIO_PROCESS, syscall(SYS_gettid), 10);      /* after everything that is seen or heard */
   while (!job.quit) { if (sem_wait(&job.go)) continue; if (job.quit) break; if (job.what) job_do(); }
   return NULL;
}
static int job_give(int what, const file_t *f, uint64_t key, int film, int copy)
{
   int i; if (job.what) return 0; if (!job.up) { sem_init(&job.go, 0, 0); if (pthread_create(&job.t, NULL, job_loop, NULL)) return 0; job.up = 1; }
   job.key = key; job.film = film; job.copy = copy; snprintf(job.path, sizeof(job.path), "%s", f->path); job.done = 0; pic_stop = 0; job.line = -1;
   if (what == J_SMALL && th.line && th.fd >= 0) for (i = 0; i < TLINES; i++) if (!th.used[i]) { job.line = i; break; }
   job.what = what; __sync_synchronize(); sem_post(&job.go); return 1;
}
static int job_answer(void)      /* returns the kind of job that has just ended. Small pictures are put away here; full ones are for the viewer to take */
{
   int w = job.what; if (!w || !job.done) return 0; __sync_synchronize();
   if (w == J_SMALL && job.ok >= 0) { small_t *s = small_new(job.key); if (s->key && job.ok) { memcpy(s->px, job.px, TSIZE); s->bad = 0; s->len = job.len; s->w = job.w; s->h = job.h; if (job.line >= 0) th.used[job.line] = 1; } }
   if (w == J_FULL && job.ok < 1) { side_free(&job.big); side_free(&job.fit); }
   job.what = 0; return w;
}
static void job_end(void) { if (!job.up) return; pic_stop = 1; job.quit = 1; sem_post(&job.go); pthread_join(job.t, NULL); if (th.fd >= 0) { close(th.fd); th.fd = -1; } card_settle(); }
/* the small picture, or the part of it that is on the screen */
static void small_draw(const uint16_t *px, int x, int y, float strength)
{
   int cx, k, st = (int)(clampf(strength, 0, 1) * 32 + .5f), n = y + TH > H ? H - y : TH, cut = TH - n; if (n < 1 || y < 0 || x < 0 || x + TW > W) return;
   for (cx = 0; cx < TW; cx++)
   {
      const uint16_t *s = px + cx * TH + cut; uint16_t *d = fb.px + (x + cx) * H + H - y - n;
      if (st >= 32) memcpy(d, s, n * 2); else for (k = 0; k < n; k++) { uint32_t o = (d[k] | (uint32_t)d[k] << 16) & 0x07e0f81f, v = (s[k] | (uint32_t)s[k] << 16) & 0x07e0f81f; o = ((o * (32 - st) + v * st) >> 5) & 0x07e0f81f; d[k] = o | o >> 16; }
   }
}
