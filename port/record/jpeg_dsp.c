/* jpeg_dsp.c : the same JPEG maker as jpeg.h for processors with the MIPS DSP instructions (release 2): two points at a time. Built with -mdspr2 and -fno-schedule-insns (a third fewer trips to the memory), only called when the processor has them.
 * Two points that lie side by side in the screen's memory are one above the other in the picture: the upper half of a word is the upper point.
 * Points have 1 bit of fraction, so that everything fits 16 bits: the largest result is 101 x 256. */
#include "jpeg.h"
typedef short v2 __attribute__((vector_size(4)));
typedef union { v2 v; uint32_t w; int16_t h[2]; } u2;
#define MULQ(a, c) __builtin_mips_mulq_rs_ph(a, c)
#define BOTH(x) ((v2){ x, x })
/* one step of the transform for two rows, o = k steps between results */
#define TURN2(d0, d1, d2, d3, d4, d5, d6, d7, o0, o1, o2, o3, o4, o5, o6, o7) { \
   v2 a0 = d0 + d7, a7 = d0 - d7, a1 = d1 + d6, a6 = d1 - d6, a2 = d2 + d5, a5 = d2 - d5, a3 = d3 + d4, a4 = d3 - d4, b0 = a0 + a3, b3 = a0 - a3, b1 = a1 + a2, z1 = MULQ(a1 - a2 + b3, c707), z2, z3, z4, z5; \
   o0 = b0 + b1; o4 = b0 - b1; o2 = b3 + z1; o6 = b3 - z1; b0 = a4 + a5; b1 = a5 + a6; b3 = a6 + a7; z5 = MULQ(b0 - b3, c382); z2 = MULQ(b0, c541) + z5; z4 = MULQ(b3, c306) + b3 + z5; z3 = MULQ(b1, c707); \
   b0 = a7 + z3; b1 = a7 - z3; o5 = b1 + z2; o3 = b1 - z2; o1 = b0 + z4; o7 = b0 - z4; }
static struct { v2 by[2][32]; int dc[2]; uint8_t at[64]; } q;      /* 1 / the divisors, in rows; where a place in the rows comes in the file */
void jpeg_fast_start(const jpeg_t *j)
{
   int t, i; for (i = 0; i < 64; i++) q.at[zig[i]] = i;
   for (t = 0; t < 2; t++) { for (i = 0; i < 64; i++) { u2 *u = (u2 *)&q.by[t][i >> 1]; u->h[i & 1] = (j->mul[t][i] + 2) >> 2; } q.dc[t] = j->mul[t][0]; }      /* mul: 2^18 / (d x 32) for 2 bits of fraction; here 2^15 / (d x 16) */
}
/* p: 8 columns of 4 pairs */
static int block2(jpeg_t *j, const v2 *p, int t, int was)
{
   const v2 c707 = BOTH(23170), c382 = BOTH(12540), c541 = BOTH(17734), c306 = BOTH(10046); const v2 *by = q.by[t]; const uint16_t *code = j->code[t * 2 + 1]; const uint8_t *len = j->len[t * 2 + 1];
   v2 f[8][4], r[32]; uint32_t m[2] = { 0, 0 }; int i, v, a, n, k, dc, last = 0;
   for (i = 0; i < 4; i++) TURN2(p[i], p[4 + i], p[8 + i], p[12 + i], p[16 + i], p[20 + i], p[24 + i], p[28 + i], f[0][i], f[1][i], f[2][i], f[3][i], f[4][i], f[5][i], f[6][i], f[7][i])
   for (i = 0; i < 4; i++)
   {
      const int *x = (const int *)f[i * 2], *y = (const int *)f[i * 2 + 1]; v2 *o = r + i, e0, e1, e2, e3, e4, e5, e6, e7;      /* turned: two columns, from the top down */
#define PAIR(k, up, down) up = __builtin_mips_precrq_ph_w(y[k], x[k]); down = (v2)__builtin_mips_append(y[k], x[k], 16);
      PAIR(0, e0, e1) PAIR(1, e2, e3) PAIR(2, e4, e5) PAIR(3, e6, e7) TURN2(e0, e1, e2, e3, e4, e5, e6, e7, o[0], o[4], o[8], o[12], o[16], o[20], o[24], o[28])
   }
   dc = ((u2 *)r)->h[0] * 2; dc = dc < 0 ? -((-dc * q.dc[t] + 131072) >> 18) : (dc * q.dc[t] + 131072) >> 18;
#define DIVIDE(i) u.v = MULQ(r[i], by[i]); if (__builtin_expect(u.w != 0, 0)) { r[i] = u.v; if (u.w & 0xffff) { k = q.at[(i) * 2]; m[k >> 5] |= 0x80000000u >> (k & 31); } if (u.w >> 16) { k = q.at[(i) * 2 + 1]; m[k >> 5] |= 0x80000000u >> (k & 31); } }
   for (i = 0; i < 32; i += 8) { u2 u; DIVIDE(i) DIVIDE(i + 1) DIVIDE(i + 2) DIVIDE(i + 3) DIVIDE(i + 4) DIVIDE(i + 5) DIVIDE(i + 6) DIVIDE(i + 7) }
   v = dc - was; a = v < 0 ? -v : v; n = a > 1023 ? 11 : j->bits_of[a]; if (v < 0) v += (1 << n) - 1; put(j, (uint32_t)j->code[t * 2][n] << n | v, j->len[t * 2][n] + n);
   m[0] &= 0x7fffffff;
   for (i = 0; i < 2; i++) while (m[i])
   {
      int z = __builtin_clz(m[i]), run; m[i] &= ~(0x80000000u >> z); z += i * 32; run = z - last - 1; last = z;
      v = ((const int16_t *)r)[zig[z]]; a = v < 0 ? -v : v; if (a > 1023) { a = 1023; v = v < 0 ? -1023 : 1023; }
      while (run > 15) { put(j, code[0xf0], len[0xf0]); run -= 16; }
      n = j->bits_of[a]; if (v < 0) v += (1 << n) - 1; z = run << 4 | n;
      if (len[z] + n <= 24) put(j, (uint32_t)code[z] << n | v, len[z] + n); else { put(j, code[z], len[z]); put(j, v, n); }
   }
   if (last < 63) put(j, code[0], len[0]);
   return dc;
}
/* 16-bit pages only. The sums are the usual ones (Y = .299 R + .587 G + .114 B ...) in whole numbers; one multiplication does two points, or Cb and Cr of four */
typedef union { v2 v; uint32_t w; __attribute__((vector_size(4))) signed char b; } u4;
typedef struct { uint32_t yr, yg, yb, cr, cg, cb, mid, m5, m6; } k_t;      /* kept in registers, and multiplied with: the compiler would make long rows of shifts of them */
static inline __attribute__((always_inline)) uint32_t four(uint32_t p, uint32_t o, v2 *to, const k_t c)      /* p, o: two points each, side by side in the picture. Cr above and Cb below, for all four */
{
   u4 r1, r2, g1, g2, b1, b2, u, mid; mid.w = c.mid;
   r1.w = p; r2.w = o; r1.v = __builtin_mips_shrl_ph(r1.v, 11); r2.v = __builtin_mips_shrl_ph(r2.v, 11); g1.w = p >> 5 & c.m6; g2.w = o >> 5 & c.m6; b1.w = p & c.m5; b2.w = o & c.m5;
   u.w = r1.w * c.yr + g1.w * c.yg + b1.w * c.yb; to[0] = __builtin_mips_shra_ph(u.v + mid.v, 7); u.w = r2.w * c.yr + g2.w * c.yg + b2.w * c.yb; to[4] = __builtin_mips_shra_ph(u.v + mid.v, 7);
   r1.w += r2.w; g1.w += g2.w; b1.w += b2.w;
   return __builtin_mips_raddu_w_qb(r1.b) * c.cr + __builtin_mips_raddu_w_qb(g1.b) * c.cg + __builtin_mips_raddu_w_qb(b1.b) * c.cb + 0x00400010u;
}
static inline __attribute__((always_inline)) void colour(uint32_t up, uint32_t down, v2 *cb, v2 *cr)
{
   u4 u; u.w = (uint32_t)__builtin_mips_append(up, down, 16); *cb = __builtin_mips_shra_ph(u.v, 7); u.v = __builtin_mips_precrq_ph_w(up, down); *cr = __builtin_mips_shra_ph(u.v, 7);
}
int jpeg_fast(jpeg_t *j, uint8_t *out, const uint16_t *page, const int *xm, const int *ym)
{
   int mx, my, x, k, dc[3] = { 0, 0, 0 }; v2 b[6][32]; k_t n = { 630, 608, 240, 263 * 65536 - 89, -108 * 65536 - 86, -43 * 65536 + 264, 0x80408040u, 0x1f001f, 0x3f003f };      /* mid: + 64 to round, - 32768 to have grey at 0 */
   __asm__("" : "+r"(n.yr), "+r"(n.yg), "+r"(n.yb), "+r"(n.cr), "+r"(n.cg), "+r"(n.cb), "+r"(n.mid), "+r"(n.m5), "+r"(n.m6));
   memcpy(out, j->head, j->head_n); j->o = out + j->head_n; j->acc = 0; j->n = 0;
   for (my = 0; my < j->h; my += 16)
   {
      const int *yy = ym + my; int near = 1; for (k = 1; k < 16; k++) if (yy[k] != yy[0] - k) near = 0;
      for (mx = 0; mx < j->w; mx += 16)
      {
         int odd = 0; const uint16_t *pg = PAGE_OF(j, page, mx, my); if (plain(j, pg, xm + mx, yy, dc)) continue;
         for (x = 0; x < 16; x++) odd |= (int)(size_t)(pg + xm[mx + x] + yy[15]);
         for (x = 0; x < 16; x += 2)
         {
            const uint16_t *s = pg + xm[mx + x], *z = pg + xm[mx + x + 1]; v2 *to = b[x >> 3] + (x & 7) * 4, *cb = b[4] + x * 2, *cr = b[5] + x * 2; uint32_t c, d;      /* blocks: upper left, upper right, lower left, lower right */
            if (near && !(odd & 3))
            {
               const uint32_t *p = (const uint32_t *)(s + yy[15]), *o = (const uint32_t *)(z + yy[15]);
#define TWO(k, to) c = four(p[7 - (k)], o[7 - (k)], to, n); d = four(p[6 - (k)], o[6 - (k)], (to) + 1, n); colour(c, d, cb + (k) / 2, cr + (k) / 2);
               TWO(0, to) TWO(2, to + 2) TWO(4, to + 64) TWO(6, to + 66)
            }
            else for (k = 0; k < 8; k += 2)
            {
               const int *y = yy + k * 2; v2 *t = to + (k >> 2) * 64 + (k & 3);
               c = four((uint32_t)s[y[0]] << 16 | s[y[1]], (uint32_t)z[y[0]] << 16 | z[y[1]], t, n); d = four((uint32_t)s[y[2]] << 16 | s[y[3]], (uint32_t)z[y[2]] << 16 | z[y[3]], t + 1, n); colour(c, d, cb + (k >> 1), cr + (k >> 1));
            }
         }
         for (k = 0; k < 4; k++) dc[0] = block2(j, b[k], 0, dc[0]);
         dc[1] = block2(j, b[4], 1, dc[1]); dc[2] = block2(j, b[5], 1, dc[2]);
      }
   }
   if (j->n) put(j, (1 << (8 - j->n)) - 1, 8 - j->n);
   *j->o++ = 0xff; *j->o++ = 0xd9; return j->o - out;
}
/* stops with SIGILL on a processor or a Linux without the instructions */
int jpeg_fast_there(void) { volatile short x = 16384; v2 a = BOTH(x); u2 u; u.v = MULQ(a, a); return u.h[0] == 8192 && __builtin_mips_append(1, 2, 16) == 0x10002; }
