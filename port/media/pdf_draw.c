/* pdf_draw.c : draws a PDF page: shapes, colours, letters and pictures */
#include "names.h"
static struct { uint8_t *px; int w, h; volatile int quit; arena_t *m; FT_Library ft; int probe; float ink[4]; } pg;      /* probe: only find out where there is something */
typedef struct { float a, b, c, d, e, f; } mat_t;
static mat_t mul(mat_t m, mat_t n) { mat_t r = { m.a * n.a + m.b * n.c, m.a * n.b + m.b * n.d, m.c * n.a + m.d * n.c, m.c * n.b + m.d * n.d, m.e * n.a + m.f * n.c + n.e, m.e * n.b + m.f * n.d + n.f }; return r; }
static mat_t mat_of(obj *o) { mat_t m = { 1, 0, 0, 1, 0, 0 }; if (real(o)->t == O_ARR && real(o)->n >= 6) { m.a = item(o, 0)->v; m.b = item(o, 1)->v; m.c = item(o, 2)->v; m.d = item(o, 3)->v; m.e = item(o, 4)->v; m.f = item(o, 5)->v; } return m; }
static int mat_turn(mat_t m, mat_t *r) { float d = m.a * m.d - m.b * m.c; if (fabsf(d) < 1e-9f) return 0; r->a = m.d / d; r->b = -m.b / d; r->c = -m.c / d; r->d = m.a / d; r->e = (m.c * m.f - m.d * m.e) / d; r->f = (m.b * m.e - m.a * m.f) / d; return 1; }
/* ---- where drawing is allowed */
typedef struct { int x0, y0, x1, y1, users; uint8_t *mask; } clip_t;
static clip_t *clip_new(int x0, int y0, int x1, int y1) { clip_t *c = calloc(1, sizeof(clip_t)); if (!c) exit(1); c->x0 = x0 < 0 ? 0 : x0; c->y0 = y0 < 0 ? 0 : y0; c->x1 = x1 > pg.w ? pg.w : x1; c->y1 = y1 > pg.h ? pg.h : y1; if (c->x1 < c->x0) c->x1 = c->x0; if (c->y1 < c->y0) c->y1 = c->y0; c->users = 1; return c; }
static void clip_drop(clip_t *c) { if (c && !--c->users) { free(c->mask); free(c); } }
/* ---- shapes: a list of lines, filled row by row: four thin rows make one, across they are exact */
typedef struct { float x, y; } pt_t;
static struct { pt_t *p; int n, room; int *sub; int nsub, sroom; pt_t at, first; int open; } path_;
typedef struct { float x0, y0, x1, y1; int dir; } edge_t;
static edge_t *edges; static int nedge, eroom;
static void path_point(float x, float y, int fresh)
{
   if (path_.n == path_.room) { void *q = realloc(path_.p, (path_.room = path_.room ? path_.room * 2 : 1024) * sizeof(pt_t)); if (!q) exit(1); path_.p = q; }
   if (fresh) { if (path_.nsub == path_.sroom) { void *q = realloc(path_.sub, (path_.sroom = path_.sroom ? path_.sroom * 2 : 128) * sizeof(int)); if (!q) exit(1); path_.sub = q; } path_.sub[path_.nsub++] = path_.n; }
   path_.p[path_.n].x = x; path_.p[path_.n++].y = y;
}
static pt_t place(mat_t m, float x, float y) { pt_t p = { clampf(m.a * x + m.c * y + m.e, -30000, 30000), clampf(m.b * x + m.d * y + m.f, -30000, 30000) }; return p; }
static void path_move(pt_t p) { path_point(p.x, p.y, 1); path_.at = path_.first = p; path_.open = 1; }
static void path_line(pt_t p) { if (!path_.open) { path_move(path_.first); } path_point(p.x, p.y, 0); path_.at = p; }
static void path_curve(pt_t b, pt_t c, pt_t d)
{
   pt_t a = path_.at; int i, n = (int)(sqrtf(fabsf(a.x - 2 * b.x + c.x) + fabsf(a.y - 2 * b.y + c.y) + fabsf(b.x - 2 * c.x + d.x) + fabsf(b.y - 2 * c.y + d.y)) * 1.1f) + 2; if (n > 60) n = 60;
   for (i = 1; i <= n; i++) { float t = (float)i / n, u = 1 - t; pt_t p = { u * u * u * a.x + 3 * u * u * t * b.x + 3 * u * t * t * c.x + t * t * t * d.x, u * u * u * a.y + 3 * u * u * t * b.y + 3 * u * t * t * c.y + t * t * t * d.y }; path_line(p); }
}
static void path_shut(void) { if (path_.open && path_.nsub) { path_line(path_.first); path_.at = path_.first; path_.open = 0; } }
static void path_clear(void) { path_.n = path_.nsub = 0; path_.open = 0; }
static void edge_add(pt_t a, pt_t b)
{
   edge_t *e; if (a.y == b.y) return; if (nedge == eroom) { void *q = realloc(edges, (eroom = eroom ? eroom * 2 : 2048) * sizeof(edge_t)); if (!q) exit(1); edges = q; }
   e = &edges[nedge++]; e->dir = a.y < b.y ? 1 : -1; if (e->dir < 0) { pt_t t = a; a = b; b = t; } e->x0 = a.x; e->y0 = a.y; e->x1 = b.x; e->y1 = b.y;
}
static void path_edges(void)
{
   int i, j; float lo = 1e9f, hi = -1e9f; nedge = 0; for (i = 0; i < path_.n; i++) { if (path_.p[i].y < lo) lo = path_.p[i].y; if (path_.p[i].y > hi) hi = path_.p[i].y; }
   if (hi - lo < .55f && path_.n > 2) { float m = (hi + lo) / 2; for (i = 0; i < path_.n; i++) path_.p[i].y = path_.p[i].y > m || (hi == lo && (i & 3) > 1) ? m + .3f : m - .3f; }      /* thin rules must not fall between the rows */
   for (i = 0; i < path_.nsub; i++) { int a = path_.sub[i], b = i + 1 < path_.nsub ? path_.sub[i + 1] : path_.n; for (j = a; j + 1 < b; j++) edge_add(path_.p[j], path_.p[j + 1]); if (b - a > 1) edge_add(path_.p[b - 1], path_.p[a]); }
}
static int by_top(const void *a, const void *b) { float d = ((const edge_t *)a)->y0 - ((const edge_t *)b)->y0; return d < 0 ? -1 : d > 0; }
typedef struct { float x; int dir; } cross_t;
/* calls row(y, x0, x1, cover) with cover 0..255 for x0..x1-1 */
static void sweep(int even, const clip_t *c, void (*row)(int, int, int, const uint8_t *, void *), void *arg)
{
   static cross_t *cr; static int croom; static int *live, lroom; int nl = 0, next = 0, y, s, i, w = c->x1 - c->x0; float *acc; uint8_t *cov; if (w < 1 || !nedge) return; qsort(edges, nedge, sizeof(edge_t), by_top);
   if (lroom < nedge) { free(live); free(cr); live = malloc((lroom = nedge + 64) * sizeof(int)); cr = malloc((croom = lroom) * sizeof(cross_t)); if (!live || !cr) exit(1); }
   acc = malloc((w + 2) * sizeof(float)); cov = malloc(w + 1); if (!acc || !cov) exit(1);
   y = (int)floorf(edges[0].y0); if (y < c->y0) y = c->y0;
   for (; y < c->y1 && (nl || next < nedge) && !pg.quit; y++)
   {
      int x0 = w, x1 = 0, any = 0; for (s = 0; s < 4; s++)
      {
         float sy = y + (s + .5f) / 4; int n = 0, k = 0, wind = 0;
         while (next < nedge && edges[next].y0 <= sy) live[nl++] = next++;
         for (i = 0; i < nl; i++) { const edge_t *e = &edges[live[i]]; if (e->y1 <= sy) continue; live[k++] = live[i]; cr[n].x = e->x0 + (e->x1 - e->x0) * (sy - e->y0) / (e->y1 - e->y0) - c->x0; cr[n++].dir = e->dir; } nl = k;
         for (i = 1; i < n; i++) { cross_t t = cr[i]; int j = i - 1; while (j >= 0 && cr[j].x > t.x) { cr[j + 1] = cr[j]; j--; } cr[j + 1] = t; }
         for (i = 0; i + 1 < n; i++)
         {
            float a, b; int ia, ib, j; wind += cr[i].dir; if (even ? !((i + 1) & 1) : !wind) continue; a = cr[i].x; b = cr[i + 1].x; if (b <= 0 || a >= w || b <= a) continue; if (a < 0) a = 0; if (b > w) b = w;
            if (!any) { any = 1; memset(acc, 0, (w + 2) * sizeof(float)); } ia = (int)a; ib = (int)b; if (ia < x0) x0 = ia; if (ib + 1 > x1) x1 = ib + 1;
            if (ia == ib) acc[ia] += b - a; else { acc[ia] += ia + 1 - a; for (j = ia + 1; j < ib; j++) acc[j] += 1; acc[ib] += b - ib; }
         }
      }
      if (!any) continue; if (x1 > w) x1 = w; for (i = x0; i < x1; i++) { float v = acc[i] * 63.75f; cov[i] = v > 255 ? 255 : (uint8_t)v; } if (x1 > x0) row(y, c->x0 + x0, c->x0 + x1, cov + x0, arg);
   }
   free(acc); free(cov);
}
typedef struct { uint8_t r, g, b; float alpha; const clip_t *clip; } paint_t;
static void put_row(int y, int x0, int x1, const uint8_t *cov, void *arg)
{
   const paint_t *p = arg; const uint8_t *m = p->clip->mask ? p->clip->mask + (size_t)(y - p->clip->y0) * (p->clip->x1 - p->clip->x0) - p->clip->x0 : NULL; uint8_t *d = pg.px + ((size_t)y * pg.w + x0) * 3; int x, a = (int)(p->alpha * 256);
   if (pg.probe) { if (p->r + p->g + p->b < 740 && a > 20) { if (x0 < pg.ink[0]) pg.ink[0] = x0; if (x1 > pg.ink[2]) pg.ink[2] = x1; if (y < pg.ink[1]) pg.ink[1] = y; if (y + 1 > pg.ink[3]) pg.ink[3] = y + 1; } return; }
   for (x = x0; x < x1; x++, d += 3) { int v = cov[x - x0]; if (m) v = v * m[x] / 255; v = v * a >> 8; if (!v) continue; if (v >= 254) { d[0] = p->r; d[1] = p->g; d[2] = p->b; } else { d[0] += (p->r - d[0]) * v / 255; d[1] += (p->g - d[1]) * v / 255; d[2] += (p->b - d[2]) * v / 255; } }
}
static void mask_row(int y, int x0, int x1, const uint8_t *cov, void *arg) { clip_t *c = arg; memcpy(c->mask + (size_t)(y - c->y0) * (c->x1 - c->x0) + x0 - c->x0, cov, x1 - x0); }
static clip_t *clip_with_path(clip_t *old, int even)      /* the old one and the path */
{
   float a = 1e9f, b = 1e9f, c = -1e9f, d = -1e9f; int i, box = path_.nsub == 1 && (path_.n == 5 || path_.n == 4), x, y; clip_t *n; for (i = 0; i < path_.n; i++) { pt_t p = path_.p[i]; if (p.x < a) a = p.x; if (p.x > c) c = p.x; if (p.y < b) b = p.y; if (p.y > d) d = p.y; }
   if (!path_.n) a = b = c = d = 0;
   if (box) for (i = 0; i < 4; i++) { pt_t p = path_.p[i], q = path_.p[(i + 1) & 3]; if (fabsf(p.x - q.x) > .02f && fabsf(p.y - q.y) > .02f) box = 0; }
   if (box) { a = roundf(a); b = roundf(b); c = roundf(c); d = roundf(d); } else { a = floorf(a); b = floorf(b); c = ceilf(c); d = ceilf(d); }
   n = clip_new((int)a > old->x0 ? (int)a : old->x0, (int)b > old->y0 ? (int)b : old->y0, (int)c < old->x1 ? (int)c : old->x1, (int)d < old->y1 ? (int)d : old->y1); if (n->x1 <= n->x0 || n->y1 <= n->y0 || (box && !old->mask)) return n;
   if (!(n->mask = calloc(n->x1 - n->x0, n->y1 - n->y0))) return n;
   if (box) memset(n->mask, 255, (size_t)(n->x1 - n->x0) * (n->y1 - n->y0)); else { path_edges(); sweep(even, n, mask_row, n); }
   if (old->mask) for (y = n->y0; y < n->y1; y++) { uint8_t *p = n->mask + (size_t)(y - n->y0) * (n->x1 - n->x0); const uint8_t *q = old->mask + (size_t)(y - old->y0) * (old->x1 - old->x0) + n->x0 - old->x0; for (x = 0; x < n->x1 - n->x0; x++) p[x] = p[x] * q[x] / 255; }
   return n;
}
/* lines become shapes: a box for each piece, and something round or sharp where two meet */
static void solid(const pt_t *p, int n) { float a = 0; int i; for (i = 0; i < n; i++) { pt_t u = p[i], v = p[(i + 1) % n]; a += u.x * v.y - v.x * u.y; } if (a >= 0) for (i = 0; i < n; i++) edge_add(p[i], p[(i + 1) % n]); else for (i = n - 1; i >= 0; i--) edge_add(p[(i + 1) % n], p[i]); }
static void blob(pt_t c, float r) { pt_t p[16]; int i, n = r < 2 ? 8 : 16; for (i = 0; i < n; i++) { p[i].x = c.x + r * cosf(i * 2 * (float)M_PI / n); p[i].y = c.y + r * sinf(i * 2 * (float)M_PI / n); } solid(p, n); }
static void stroke_run(const pt_t *p, int n, int shut, float r, int cap, int join, float miter)
{
   int i, last = -1; pt_t d0 = { 0, 0 }, dfirst = { 0, 0 }; int have = 0;
   if (n < 2 || (n == 2 && p[0].x == p[1].x && p[0].y == p[1].y)) { if (n && cap == 1) blob(p[0], r); return; }
   for (i = 0; i + 1 < n + shut; i++)
   {
      pt_t a = p[i % n], b = p[(i + 1) % n], q[4], d = { b.x - a.x, b.y - a.y }; float l = sqrtf(d.x * d.x + d.y * d.y); if (l < 1e-4f) continue; d.x /= l; d.y /= l; if (!have) dfirst = d;
      if (cap == 2 && !shut && !have) { a.x -= d.x * r; a.y -= d.y * r; } if (cap == 2 && !shut && i + 2 >= n) { b.x += d.x * r; b.y += d.y * r; }
      q[0].x = a.x - d.y * r; q[0].y = a.y + d.x * r; q[1].x = b.x - d.y * r; q[1].y = b.y + d.x * r; q[2].x = b.x + d.y * r; q[2].y = b.y - d.x * r; q[3].x = a.x + d.y * r; q[3].y = a.y - d.x * r; solid(q, 4);
      if (have && r > .6f)
      {
         float cr = d0.x * d.y - d0.y * d.x, dt = d0.x * d.x + d0.y * d.y; a = p[i % n];
         if (fabsf(cr) > .02f || dt < 0) { if (join == 1) blob(a, r); else { float s = cr > 0 ? -1 : 1, k = 2 / (1 + dt); pt_t t[4]; int m = 3; t[0] = a; t[1].x = a.x - d0.y * r * s; t[1].y = a.y + d0.x * r * s; t[2].x = a.x - d.y * r * s; t[2].y = a.y + d.x * r * s; if (join == 0 && dt > -.99f && sqrtf(k) <= miter) { float mx = -(d0.y + d.y) * s, my = (d0.x + d.x) * s, z = r / (1 + dt); t[3] = t[2]; t[2].x = a.x + mx * z; t[2].y = a.y + my * z; m = 4; } solid(t, m); } }
      }
      d0 = d; have = 1; last = i;
   }
   (void)last; if (!shut && cap == 1 && r > .6f) { blob(p[0], r); blob(p[n - 1], r); } if (shut && have && r > .6f && join != 2) { (void)dfirst; blob(p[0], join == 1 ? r : r * .9f); }
}
static void stroke_edges(float r, int cap, int join, float miter, const float *dash, int nd, float phase)
{
   int i, j; float sum = 0; nedge = 0; for (i = 0; i < nd; i++) sum += dash[i]; if (sum < .5f) nd = 0;
   for (i = 0; i < path_.nsub; i++)
   {
      int a = path_.sub[i], b = i + 1 < path_.nsub ? path_.sub[i + 1] : path_.n, n = b - a, shut; pt_t *p = path_.p + a; shut = n > 2 && fabsf(p[0].x - p[n - 1].x) < .001f && fabsf(p[0].y - p[n - 1].y) < .001f; if (!nd) { stroke_run(p, shut ? n - 1 : n, shut, r, cap, join, miter); continue; }
      {
         int k = 0, on = 1; float left, ph = fmodf(phase, sum * 2); pt_t *q = malloc((n + 2) * sizeof(pt_t)); int m = 0; if (!q) return; while (ph >= dash[k % nd]) { ph -= dash[k % nd]; k++; on = !on; if (k > 100) break; } left = dash[k % nd] - ph; if (on) q[m++] = p[0];
         for (j = 0; j + 1 < n; j++) { pt_t s = p[j], e = p[j + 1]; float l = hypotf(e.x - s.x, e.y - s.y), done = 0; if (l > 20000) break; while (l - done > left) { pt_t t = { s.x + (e.x - s.x) * (done + left) / l, s.y + (e.y - s.y) * (done + left) / l }; done += left; if (on) { q[m++] = t; stroke_run(q, m, 0, r, cap, join, miter); m = 0; } else { m = 0; q[m++] = t; } on = !on; k++; left = dash[k % nd]; if (left < .05f) left = .05f; } left -= l - done; if (on) { if (m > n) m = n; q[m++] = e; } }
         if (on && m > 1) stroke_run(q, m, 0, r, cap, join, miter); free(q);
      }
   }
}
/* ---- small formulas inside the file */
static obj *fn_table, *fn_text;      /* the formula unpacked last, of each kind */
static void formula(obj *f, const float *in, int ni, float *out, int *no)
{
   int t = (int)number(get(f, "FunctionType"), -1), i, j, k; obj *dm = get(f, "Domain"), *rg = get(f, "Range"); float x[8]; f = real(f); if (f->t == O_ARR) { for (i = 0, k = 0; i < f->n && i < 8; i++) { int n = 0; formula(f->a[i], in, ni, out + k, &n); k += n ? 1 : 0; } *no = k; return; }
   if (ni > 8) ni = 8; for (i = 0; i < ni; i++) { x[i] = in[i]; if (dm->n >= i * 2 + 2) x[i] = clampf(x[i], item(dm, i * 2)->v, item(dm, i * 2 + 1)->v); } *no = 0;
   if (t == 2) { obj *a = get(f, "C0"), *b = get(f, "C1"); float n = number(get(f, "N"), 1), p = n == 1 ? x[0] : powf(x[0], n); k = a->t == O_ARR ? a->n : b->t == O_ARR ? b->n : 1; if (k > 32) k = 32; for (i = 0; i < k; i++) { float c0 = a->t == O_ARR ? item(a, i)->v : 0, c1 = b->t == O_ARR ? item(b, i)->v : 1; out[i] = c0 + p * (c1 - c0); } *no = k; }
   else if (t == 3)
   {
      obj *fs = get(f, "Functions"), *bd = get(f, "Bounds"), *en = get(f, "Encode"); float lo = item(dm, 0)->v, hi = item(dm, 1)->v, a = lo, b = hi, e0, e1, v; for (i = 0; i < bd->n && x[0] >= item(bd, i)->v; i++) {} if (i >= fs->n) i = fs->n - 1; if (i < 0) return; if (i) a = item(bd, i - 1)->v; if (i < bd->n) b = item(bd, i)->v;
      e0 = item(en, i * 2)->v; e1 = item(en, i * 2 + 1)->v; v = b > a ? e0 + (x[0] - a) / (b - a) * (e1 - e0) : e0; formula(fs->a[i], &v, 1, out, no);
   }
   else if (t == 0)
   {
      size_t n; static uint8_t *d; static size_t had_n; obj *sz = get(f, "Size"), *en = get(f, "Encode"), *de = get(f, "Decode"); int bits = (int)number(get(f, "BitsPerSample"), 8); long at = 0, step = 1; float fr = 0; long st0 = 0; k = rg->n / 2; if (k > 32) k = 32; if (fn_table != f) { free(d); d = data_of(f, &had_n, NULL, NULL); fn_table = f; } n = had_n; if (!d || (bits != 8 && bits != 16)) return;
      for (i = 0; i < ni; i++) { int s = (int)item(sz, i)->v; float a = item(dm, i * 2)->v, b = item(dm, i * 2 + 1)->v, e0 = en->t == O_ARR ? item(en, i * 2)->v : 0, e1 = en->t == O_ARR ? item(en, i * 2 + 1)->v : s - 1, v = b > a ? e0 + (x[i] - a) / (b - a) * (e1 - e0) : 0; v = clampf(v, 0, s - 1); if (!i) { at += (int)v; fr = v - (int)v; st0 = (int)v + 1 < s ? 1 : 0; } else at += (long)(v + .5f) * step; step *= s; }
      for (j = 0; j < k; j++) { float v[2]; int q; for (q = 0; q < 2; q++) { size_t p = (size_t)(at + (q ? st0 : 0)) * k + j; v[q] = bits == 8 ? p < n ? d[p] / 255.f : 0 : p * 2 + 1 < n ? (d[p * 2] << 8 | d[p * 2 + 1]) / 65535.f : 0; } { float r = v[0] + (v[1] - v[0]) * fr, a = item(de->t == O_ARR ? de : rg, j * 2)->v, b = item(de->t == O_ARR ? de : rg, j * 2 + 1)->v; out[j] = a + r * (b - a); } } *no = k;
   }
   else if (t == 4)
   {
      size_t n; static uint8_t *d; static size_t had_n; static float s[128]; int sp = 0, run[32], depth = 0; const char *p, *e; if (fn_text != f) { free(d); d = data_of(f, &had_n, NULL, NULL); fn_text = f; } n = had_n; if (!d) return; for (i = 0; i < ni; i++) s[sp++] = x[i]; p = (char *)d; e = p + n; (void)run; (void)depth;
      /* { } blocks: 'if' and 'ifelse' look back, so remember where blocks were */
      { struct { const char *a, *b; } blk[2] = { { 0 } }; struct { const char *ret; } call[24]; int nc = 0; while (p < e && *p != '{') p++; p++;
        for (;;)
        {
           char w[16]; int l = 0; while (p < e && is_space((uint8_t)*p)) p++; if (p >= e) break; if (*p == '}') { if (!nc) break; p = call[--nc].ret; continue; }
           if (*p == '{') { int dp = 0; const char *a = p + 1; for (; p < e; p++) { if (*p == '{') dp++; if (*p == '}' && !--dp) break; } blk[0] = blk[1]; blk[1].a = a; blk[1].b = p; p++; continue; }
           while (p < e && !is_space((uint8_t)*p) && *p != '{' && *p != '}' && l < 15) w[l++] = *p++; w[l] = 0; if (sp > 100) break;
#define A s[sp - 1]
#define B s[sp - 2]
           if (isdigit((uint8_t)*w) || *w == '-' || *w == '.') { s[sp++] = strtof(w, NULL); continue; }
           if (!strcmp(w, "true")) { s[sp++] = 1; continue; } if (!strcmp(w, "false")) { s[sp++] = 0; continue; } if (sp < 1) break;
           if (!strcmp(w, "pop")) sp--; else if (!strcmp(w, "dup")) { s[sp] = A; sp++; } else if (!strcmp(w, "neg")) A = -A; else if (!strcmp(w, "abs")) A = fabsf(A); else if (!strcmp(w, "sqrt")) A = sqrtf(A); else if (!strcmp(w, "round")) A = roundf(A); else if (!strcmp(w, "floor")) A = floorf(A); else if (!strcmp(w, "ceiling")) A = ceilf(A); else if (!strcmp(w, "truncate") || !strcmp(w, "cvi")) A = truncf(A); else if (!strcmp(w, "cvr")) {} else if (!strcmp(w, "not")) A = !A; else if (!strcmp(w, "sin")) A = sinf(A * (float)M_PI / 180); else if (!strcmp(w, "cos")) A = cosf(A * (float)M_PI / 180); else if (!strcmp(w, "ln")) A = logf(A); else if (!strcmp(w, "log")) A = log10f(A);
           else if (!strcmp(w, "copy")) { int c = (int)A; sp--; if (c < 0 || c > sp) break; for (i = 0; i < c; i++) s[sp + i] = s[sp - c + i]; sp += c; } else if (!strcmp(w, "index")) { int c = (int)A; if (c < 0 || c > sp - 2) break; A = s[sp - 2 - c]; }
           else if (!strcmp(w, "roll")) { int q = (int)A, c; float u[64]; sp--; c = (int)A; sp--; if (c < 1 || c > sp || c > 64) break; q = ((q % c) + c) % c; for (i = 0; i < c; i++) u[(i + q) % c] = s[sp - c + i]; memcpy(s + sp - c, u, c * sizeof(float)); }
           else if (!strcmp(w, "if")) { int c = A != 0; sp--; if (c && nc < 24) { call[nc++].ret = p; p = blk[1].a; } } else if (!strcmp(w, "ifelse")) { int c = A != 0; sp--; if (nc < 24) { call[nc++].ret = p; p = c ? blk[0].a : blk[1].a; } }
           else { if (sp < 2) break; if (!strcmp(w, "exch")) { float u = A; A = B; B = u; continue; } if (!strcmp(w, "add")) B += A; else if (!strcmp(w, "sub")) B -= A; else if (!strcmp(w, "mul")) B *= A; else if (!strcmp(w, "div")) B = A ? B / A : 0; else if (!strcmp(w, "idiv")) B = (int)A ? (int)B / (int)A : 0; else if (!strcmp(w, "mod")) B = (int)A ? (int)B % (int)A : 0; else if (!strcmp(w, "exp")) B = powf(B, A); else if (!strcmp(w, "atan")) B = atan2f(B, A) * 180 / (float)M_PI; else if (!strcmp(w, "eq")) B = B == A; else if (!strcmp(w, "ne")) B = B != A; else if (!strcmp(w, "gt")) B = B > A; else if (!strcmp(w, "ge")) B = B >= A; else if (!strcmp(w, "lt")) B = B < A; else if (!strcmp(w, "le")) B = B <= A; else if (!strcmp(w, "and")) B = (int)B & (int)A; else if (!strcmp(w, "or")) B = (int)B | (int)A; else if (!strcmp(w, "xor")) B = (int)B ^ (int)A; sp--; }
#undef A
#undef B
        } }
      k = rg->n / 2; if (k > 32) k = 32; for (i = 0; i < k; i++) out[i] = sp - k + i >= 0 ? s[sp - k + i] : 0; *no = k;
   }
   for (i = 0; i < *no && i * 2 + 1 < rg->n; i++) out[i] = clampf(out[i], item(rg, i * 2)->v, item(rg, i * 2 + 1)->v);
}
/* ---- colours */
enum { C_GRAY = 1, C_RGB = 3, C_CMYK, C_LAB, C_INDEX, C_TINT, C_PATTERN };
typedef struct cs { int kind, n, top; struct cs *base; obj *fn; const uint8_t *look; size_t nlook; } cs_t;
static cs_t cs_gray = { C_GRAY, 1, 0, NULL, NULL, NULL, 0 }, cs_rgb = { C_RGB, 3, 0, NULL, NULL, NULL, 0 }, cs_cmyk = { C_CMYK, 4, 0, NULL, NULL, NULL, 0 };
static cs_t *space_of(obj *o, obj *res, int deep)
{
   cs_t *c; const char *s; o = real(o); if (deep > 8) return &cs_gray;
   if (o->t == O_NAME) { s = o->s; if (!strcmp(s, "DeviceGray") || !strcmp(s, "G") || !strcmp(s, "CalGray")) return &cs_gray; if (!strcmp(s, "DeviceRGB") || !strcmp(s, "RGB") || !strcmp(s, "CalRGB")) return &cs_rgb; if (!strcmp(s, "DeviceCMYK") || !strcmp(s, "CMYK")) return &cs_cmyk; if (!strcmp(s, "Pattern")) { c = take(&pg.m, sizeof(cs_t)); c->kind = C_PATTERN; return c; } { obj *q = get(get(res, "ColorSpace"), s); return q->t == O_NULL ? &cs_gray : space_of(q, &nothing, deep + 1); } }
   if (o->t != O_ARR || !o->n || item(o, 0)->t != O_NAME) return &cs_gray; s = item(o, 0)->s;
   if (!strcmp(s, "ICCBased")) { int n = (int)number(get(item(o, 1), "N"), 3); return n == 1 ? &cs_gray : n == 4 ? &cs_cmyk : &cs_rgb; } if (o->n == 1 || !strncmp(s, "Cal", 3)) return space_of(item(o, 0), res, deep + 1);
   c = take(&pg.m, sizeof(cs_t));
   if (!strcmp(s, "Lab")) { c->kind = C_LAB; c->n = 3; return c; } if (!strcmp(s, "Pattern")) { c->kind = C_PATTERN; c->base = space_of(item(o, 1), res, deep + 1); return c; }
   if (!strcmp(s, "Indexed") || !strcmp(s, "I")) { obj *l = item(o, 3); c->kind = C_INDEX; c->n = 1; c->base = space_of(item(o, 1), res, deep + 1); c->top = (int)number(item(o, 2), 255); if (l->t == O_STR) { c->look = (uint8_t *)l->s; c->nlook = l->n; } else { size_t n; uint8_t *d = data_of(l, &n, NULL, NULL), *k; if (d) { k = take(&pg.m, n + 1); memcpy(k, d, n); free(d); c->look = k; c->nlook = n; } } return c; }
   if (!strcmp(s, "Separation") || !strcmp(s, "DeviceN")) { c->kind = C_TINT; c->n = !strcmp(s, "DeviceN") ? item(o, 1)->n : 1; if (c->n > 32) c->n = 32; c->base = space_of(item(o, 2), res, deep + 1); c->fn = item(o, 3); return c; } return &cs_gray;
}
static uint8_t byte(float v) { return v <= 0 ? 0 : v >= 1 ? 255 : (uint8_t)(v * 255 + .5f); }
static void to_rgb(const cs_t *c, const float *v, uint8_t *o)
{
   float t[32]; int i, n = 0; switch (c->kind)
   {
   case C_GRAY: o[0] = o[1] = o[2] = byte(v[0]); return; case C_RGB: o[0] = byte(v[0]); o[1] = byte(v[1]); o[2] = byte(v[2]); return;
   case C_CMYK: { float k = 1 - clampf(v[3], 0, 1); o[0] = byte((1 - clampf(v[0], 0, 1)) * k); o[1] = byte((1 - .9f * clampf(v[1], 0, 1)) * k); o[2] = byte((1 - .9f * clampf(v[2], 0, 1)) * k); return; }
   case C_LAB: { float m = (v[0] + 16) / 116, x = m + v[1] / 500, z = m - v[2] / 200, X, Y, Z, r[3]; X = .9505f * (x > .2069f ? x * x * x : (x - .1379f) * .1284f); Y = m > .2069f ? m * m * m : (m - .1379f) * .1284f; Z = 1.089f * (z > .2069f ? z * z * z : (z - .1379f) * .1284f); r[0] = 3.2406f * X - 1.5372f * Y - .4986f * Z; r[1] = -.9689f * X + 1.8758f * Y + .0415f * Z; r[2] = .0557f * X - .204f * Y + 1.057f * Z; for (i = 0; i < 3; i++) o[i] = byte(r[i] <= .0031f ? 12.92f * r[i] : 1.055f * powf(r[i], 1 / 2.4f) - .055f); return; }
   case C_INDEX: { int k = (int)v[0]; if (k < 0) k = 0; if (k > c->top) k = c->top; for (i = 0; i < c->base->n && i < 32; i++) { size_t p = (size_t)k * c->base->n + i; t[i] = p < c->nlook ? c->look[p] / 255.f : 0; } if (c->base->kind == C_LAB) { t[0] *= 100; t[1] = t[1] * 255 - 128; t[2] = t[2] * 255 - 128; } to_rgb(c->base, t, o); return; }
   case C_TINT: memset(t, 0, sizeof(t)); formula(c->fn, v, c->n, t, &n); to_rgb(c->base, t, o); return; default: o[0] = o[1] = o[2] = 128;
   }
}
