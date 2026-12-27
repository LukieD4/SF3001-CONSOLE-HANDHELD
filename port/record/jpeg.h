/* jpeg.h : a small, quick JPEG maker for the console's recordings (half colour resolution, the usual tables of the standard).
 * The screen is on its side: point (x, y) of the picture is at page[xm[x] + ym[y]]. */
#pragma once
#include <stdint.h>
#include <string.h>
typedef struct
{
   int w, h, head_n; uint8_t head[700]; uint32_t r[32], g[64], b[32];      /* one sum gives Y (2 bits of fraction), Cb and Cr (1 bit) */
   int32_t mul[2][64], low[2][64]; uint16_t code[4][256]; uint8_t len[4][256]; uint8_t bits_of[1024];
   uint8_t *o; uint32_t acc; int n;
   const uint8_t *hit; const void *other;      /* blocks (54 in a row) that come from another copy of the page: those with a message over them */
} jpeg_t;
#define PAGE_OF(j, page, mx, my) ((j)->hit && (j)->hit[((my) >> 4) * 54 + ((mx) >> 4)] ? (j)->other : (const void *)(page))
static const uint8_t zig[64] = { 0,1,8,16,9,2,3,10,17,24,32,25,18,11,4,5,12,19,26,33,40,48,41,34,27,20,13,6,7,14,21,28,35,42,49,56,57,50,43,36,29,22,15,23,30,37,44,51,58,59,52,45,38,31,39,46,53,60,61,54,47,55,62,63 };
static const uint8_t std_q[2][64] = {      /* in rows */
   { 16,11,10,16,24,40,51,61,12,12,14,19,26,58,60,55,14,13,16,24,40,57,69,56,14,17,22,29,51,87,80,62,18,22,37,56,68,109,103,77,24,35,55,64,81,104,113,92,49,64,78,87,103,121,120,101,72,92,95,98,112,100,103,99 },
   { 17,18,24,47,99,99,99,99,18,21,26,66,99,99,99,99,24,26,56,99,99,99,99,99,47,66,99,99,99,99,99,99,99,99,99,99,99,99,99,99,99,99,99,99,99,99,99,99,99,99,99,99,99,99,99,99,99,99,99,99,99,99,99,99 } };
static const uint8_t huff_n[4][16] = { { 0,1,5,1,1,1,1,1,1,0,0,0,0,0,0,0 }, { 0,2,1,3,3,2,4,3,5,5,4,4,0,0,1,0x7d }, { 0,3,1,1,1,1,1,1,1,1,1,0,0,0,0,0 }, { 0,2,1,2,4,4,3,4,7,5,4,4,0,1,2,0x77 } };      /* Y: DC, AC; colour: DC, AC */
static const uint8_t huff_dc[12] = { 0,1,2,3,4,5,6,7,8,9,10,11 };
static const uint8_t huff_ac[2][162] = {
   { 1,2,3,0,4,17,5,18,33,49,65,6,19,81,97,7,34,113,20,50,129,145,161,8,35,66,177,193,21,82,209,240,36,51,98,114,130,9,10,22,23,24,25,26,37,38,39,40,41,42,52,53,54,55,56,57,58,67,68,69,70,71,72,73,74,83,84,85,86,87,88,89,90,99,100,101,102,103,104,105,106,115,116,117,118,119,120,121,122,131,132,133,134,135,136,137,138,146,147,148,149,150,151,152,153,154,162,163,164,165,166,167,168,169,170,178,179,180,181,182,183,184,185,186,194,195,196,197,198,199,200,201,202,210,211,212,213,214,215,216,217,218,225,226,227,228,229,230,231,232,233,234,241,242,243,244,245,246,247,248,249,250 },
   { 0,1,2,3,17,4,5,33,49,6,18,65,81,7,97,113,19,34,50,129,8,20,66,145,161,177,193,9,35,51,82,240,21,98,114,209,10,22,36,52,225,37,241,23,24,25,26,38,39,40,41,42,53,54,55,56,57,58,67,68,69,70,71,72,73,74,83,84,85,86,87,88,89,90,99,100,101,102,103,104,105,106,115,116,117,118,119,120,121,122,130,131,132,133,134,135,136,137,138,146,147,148,149,150,151,152,153,154,162,163,164,165,166,167,168,169,170,178,179,180,181,182,183,184,185,186,194,195,196,197,198,199,200,201,202,210,211,212,213,214,215,216,217,218,226,227,228,229,230,231,232,233,234,242,243,244,245,246,247,248,249,250 } };
static uint8_t *seg(uint8_t *p, int mark, int len) { p[0] = 0xff; p[1] = mark; p[2] = len >> 8; p[3] = len; return p + 4; }
/* wide : tall is the shape of one point of the picture, for players (1 : 1 when it is square) */
static void jpeg_start(jpeg_t *j, int w, int h, int quality, int wide, int tall)
{
   static const double aan[8] = { 1, 1.387039845, 1.306562965, 1.175875602, 1, .785694958, .541196100, .275899379 };
   int i, k, t, scale = quality < 50 ? 5000 / quality : 200 - quality * 2; uint8_t *p = j->head, q[2][64]; memset(j, 0, sizeof(*j)); j->w = w; j->h = h;
   for (t = 0; t < 2; t++) for (i = 0; i < 64; i++) { double d; k = (std_q[t][i] * scale + 50) / 100; q[t][i] = k = k < 1 ? 1 : k > 255 ? 255 : k; d = k * aan[i >> 3] * aan[i & 7] * 32; j->mul[t][i] = (int32_t)(262144 / d + .5); j->low[t][i] = (int32_t)(d / 2 * .9999); }
   for (i = 1; i < 1024; i++) for (k = i; k; k >>= 1) j->bits_of[i]++;
   for (t = 0; t < 4; t++) { const uint8_t *v = t & 1 ? huff_ac[t >> 1] : huff_dc; int c = 0, n; for (i = 0; i < 16; i++, c <<= 1) for (n = 0; n < huff_n[t][i]; n++, v++) { j->code[t][*v] = c++; j->len[t][*v] = i + 1; } }
   for (i = 0; i < 64; i++)
   {
      double f = i * 255. / 31, g = i * 255. / 63; 
      if (i < 32) { j->r[i] = (uint32_t)(.299 * f * 4 + .5) | (uint32_t)(.168736 * (255 - f) * 2 + .5) << 10 | (uint32_t)(f + .5) << 21; j->b[i] = (uint32_t)(.114 * f * 4 + .5) | (uint32_t)(f + .5) << 10 | (uint32_t)(.081312 * (255 - f) * 2 + .5) << 21; }
      j->g[i] = (uint32_t)(.587 * g * 4 + .5) | (uint32_t)(.331264 * (255 - g) * 2 + .5) << 10 | (uint32_t)(.418688 * (255 - g) * 2 + .5) << 21;
   }
   *p++ = 0xff; *p++ = 0xd8; p = seg(p, 0xe0, 16); memcpy(p, "JFIF\0\1\1\0\0\1\0\1\0\0", 14); p[8] = wide >> 8; p[9] = wide; p[10] = tall >> 8; p[11] = tall; p += 14;
   for (t = 0; t < 2; t++) { p = seg(p, 0xdb, 67); *p++ = t; for (i = 0; i < 64; i++) *p++ = q[t][zig[i]]; }
   p = seg(p, 0xc0, 17); *p++ = 8; *p++ = h >> 8; *p++ = h; *p++ = w >> 8; *p++ = w; memcpy(p, "\3\1\x22\0\2\x11\1\3\x11\1", 10); p += 10;
   for (t = 0; t < 4; t++) { int n = t & 1 ? 162 : 12; p = seg(p, 0xc4, 19 + n); *p++ = (t & 1) << 4 | t >> 1; memcpy(p, huff_n[t], 16); memcpy(p + 16, t & 1 ? huff_ac[t >> 1] : huff_dc, n); p += 16 + n; }
   p = seg(p, 0xda, 12); memcpy(p, "\3\1\0\2\x11\3\x11\0\x3f\0", 10); p += 10; j->head_n = p - j->head;
}
#define MUL(a, c) ((a) * (c) >> 8)      /* c: 8 bits of fraction */
#define TURN(d0, d1, d2, d3, d4, d5, d6, d7, o0, o1, o2, o3, o4, o5, o6, o7) { \
   int a0 = d0 + d7, a7 = d0 - d7, a1 = d1 + d6, a6 = d1 - d6, a2 = d2 + d5, a5 = d2 - d5, a3 = d3 + d4, a4 = d3 - d4, b0 = a0 + a3, b3 = a0 - a3, b1 = a1 + a2, z1 = MUL(a1 - a2 + b3, 181), z2, z3, z4, z5; \
   o0 = b0 + b1; o4 = b0 - b1; o2 = b3 + z1; o6 = b3 - z1; b0 = a4 + a5; b1 = a5 + a6; b3 = a6 + a7; z5 = MUL(b0 - b3, 98); z2 = MUL(b0, 139) + z5; z4 = MUL(b3, 334) + z5; z3 = MUL(b1, 181); \
   b0 = a7 + z3; b1 = a7 - z3; o5 = b1 + z2; o3 = b1 - z2; o1 = b0 + z4; o7 = b0 - z4; }
/* built into every place that uses it: called as a function it makes a picture take a third longer */
static inline __attribute__((always_inline)) void put(jpeg_t *j, uint32_t v, int n)      /* up to 25 bits */
{
   uint32_t a = j->acc << n | v; int k = j->n + n; uint8_t *o = j->o;
   while (k >= 8) { uint8_t c = a >> (k - 8); *o++ = c; if (c == 0xff) *o++ = 0; k -= 8; }
   j->o = o; j->acc = a & 0xff; j->n = k;
}
static int block(jpeg_t *j, int *d, int t, int was)
{
   const int32_t *mul = j->mul[t], *low = j->low[t]; const uint16_t *code = j->code[t * 2 + 1]; const uint8_t *len = j->len[t * 2 + 1]; int i, v, a, n, run = 0, dc, *p;
   for (p = d; p < d + 64; p += 8) TURN(p[0], p[1], p[2], p[3], p[4], p[5], p[6], p[7], p[0], p[1], p[2], p[3], p[4], p[5], p[6], p[7])
   for (p = d; p < d + 8; p++) TURN(p[0], p[8], p[16], p[24], p[32], p[40], p[48], p[56], p[0], p[8], p[16], p[24], p[32], p[40], p[48], p[56])
   dc = d[0] < 0 ? -((-d[0] * mul[0] + 131072) >> 18) : (d[0] * mul[0] + 131072) >> 18;
   v = dc - was; a = v < 0 ? -v : v; n = a > 1023 ? 11 : j->bits_of[a]; if (v < 0) v += (1 << n) - 1; put(j, (uint32_t)j->code[t * 2][n] << n | v, j->len[t * 2][n] + n);
   for (i = 1; i < 64; i++)
   {
      int z = zig[i], c = d[z], l = low[z];
      if ((unsigned)(c + l) <= (unsigned)(2 * l)) { run++; continue; }
      a = ((c < 0 ? -c : c) * mul[z] + 131072) >> 18; if (!a) { run++; continue; } if (a > 1023) a = 1023;
      while (run > 15) { put(j, code[0xf0], len[0xf0]); run -= 16; }
      n = j->bits_of[a]; v = c < 0 ? (1 << n) - 1 - a : a; z = run << 4 | n; run = 0;
      if (len[z] + n <= 24) put(j, (uint32_t)code[z] << n | v, len[z] + n); else { put(j, code[z], len[z]); put(j, v, n); }
   }
   if (run) put(j, code[0], len[0]);
   return dc;
}
/* a block of one colour, such as the black bars beside a game */
static __attribute__((noinline)) int plain_block(jpeg_t *j, int value, int t, int was)
{
   int d = value * 64, dc = d < 0 ? -((-d * j->mul[t][0] + 131072) >> 18) : (d * j->mul[t][0] + 131072) >> 18, v = dc - was, a = v < 0 ? -v : v, n = a > 1023 ? 11 : j->bits_of[a]; if (v < 0) v += (1 << n) - 1;
   put(j, (uint32_t)j->code[t * 2][n] << n | v, j->len[t * 2][n] + n); put(j, j->code[t * 2 + 1][0], j->len[t * 2 + 1][0]); return dc;
}
/* 1 = these 16 x 16 points were one colour, and are written. The points of a column lie side by side in the memory: two are compared at a time, and a column that is the same as the one before is not looked at again */
static __attribute__((noinline)) int plain(jpeg_t *j, const uint16_t *s, const int *xm, const int *ym, int *dc)
{
   const int lo = ym[15], n = ym[0] - lo + 1; const uint32_t v = s[xm[0] + lo], vv = v << 16 | v; int was = -1, x, y, k; uint32_t t, u;
   for (x = 0; x < 16; x++)
   {
      const uint16_t *l; const uint32_t *w; if (xm[x] == was) continue; was = xm[x]; l = s + was + lo; y = n; if ((size_t)l & 2) { if (*l != v) return 0; l++; y--; }
      for (w = (const uint32_t *)l; y >= 2; y -= 2) if (*w++ != vv) return 0;
      if (y && *(const uint16_t *)w != v) return 0;
   }
   t = j->r[v >> 11] + j->g[v >> 5 & 63] + j->b[v & 31]; u = (t >> 10) * 4; for (k = 0; k < 4; k++) dc[0] = plain_block(j, (int)(t & 1023) - 512, 0, dc[0]);
   dc[1] = plain_block(j, (int)((u & 2047) >> 1) - 510, 1, dc[1]); dc[2] = plain_block(j, (int)(u >> 12) - 510, 1, dc[2]); return 1;
}
/* out needs w * h * 2 bytes. deep: 4 bytes a point instead of 2. xm and ym have the size rounded up to whole blocks of 16 */
static int jpeg_make(jpeg_t *j, uint8_t *out, const void *page, int deep, const int *xm, const int *ym)
{
   int mx, my, x, y, k, dc[3] = { 0, 0, 0 }, b[6][64]; const uint32_t *r = j->r, *g = j->g, *bl = j->b;
   memcpy(out, j->head, j->head_n); j->o = out + j->head_n; j->acc = 0; j->n = 0;
   for (my = 0; my < j->h; my += 16) for (mx = 0; mx < j->w; mx += 16)
   {
      uint32_t c[8] = { 0 }; const void *pg = PAGE_OF(j, page, mx, my);
      if (!deep && plain(j, (const uint16_t *)pg, xm + mx, ym + my, dc)) continue;
      for (x = 0; x < 16; x++)
      {
         const uint16_t *s = (const uint16_t *)pg + xm[mx + x]; const uint32_t *s4 = (const uint32_t *)pg + xm[mx + x]; const int *yy = ym + my; int *to = b[x >> 3] + (x & 7), *cb = b[4] + (x >> 1), *cr = b[5] + (x >> 1);
         for (y = 0; y < 16; y += 2)
         {
            uint32_t p, q, t, u; if (deep) { p = s4[yy[y]]; q = s4[yy[y + 1]]; p = (p >> 8 & 0xf800) | (p >> 5 & 0x7e0) | (p >> 3 & 31); q = (q >> 8 & 0xf800) | (q >> 5 & 0x7e0) | (q >> 3 & 31); } else { p = s[yy[y]]; q = s[yy[y + 1]]; }
            t = r[p >> 11] + g[p >> 5 & 63] + bl[p & 31]; u = p == q ? t : r[q >> 11] + g[q >> 5 & 63] + bl[q & 31];
            if (y == 8) to += 128 - 64;
            to[y * 8] = (int)(t & 1023) - 512; to[y * 8 + 8] = (int)(u & 1023) - 512; t = (t >> 10) + (u >> 10);
            if (!(x & 1)) c[y >> 1] = t; else { t += c[y >> 1]; cb[y * 4] = (int)((t & 2047) >> 1) - 510; cr[y * 4] = (int)(t >> 12) - 510; }
         }
      }
      for (k = 0; k < 4; k++) dc[0] = block(j, b[k], 0, dc[0]);
      dc[1] = block(j, b[4], 1, dc[1]); dc[2] = block(j, b[5], 1, dc[2]);
   }
   if (j->n) put(j, (1 << (8 - j->n)) - 1, 8 - j->n);
   *j->o++ = 0xff; *j->o++ = 0xd9; return j->o - out;
}
