/* img.c : pictures: loading (JPEG at a reduced size, PNG, BMP, GIF), turning, and drawing onto the sideways screen */
#include <setjmp.h>
#include <jpeglib.h>
#define STB_IMAGE_IMPLEMENTATION
#define STBI_NO_JPEG
#define STBI_NO_PSD
#define STBI_NO_HDR
#define STBI_NO_PIC
#define STBI_NO_PNM
#define STBI_NO_LINEAR
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wall"
#pragma GCC diagnostic ignored "-Wextra"
#include "third/stb_image.h"
#pragma GCC diagnostic pop

typedef struct { int w, h; uint8_t *px; } pic_t;      /* 3 bytes a pixel */
static void pic_free(pic_t *p) { free(p->px); memset(p, 0, sizeof(*p)); }
static volatile int pic_stop, art_off;      /* give up the picture being read; leave the covers of songs alone */
static uint8_t *file_load(const char *path, size_t most, size_t *size)      /* a zero is added at the end */
{
   struct stat st; uint8_t *b = NULL; size_t n = 0; int d = open(path, O_RDONLY); if (d < 0) return NULL;
   if (!fstat(d, &st) && st.st_size > 0 && (size_t)st.st_size <= most && (b = malloc(st.st_size + 1))) { while (n < (size_t)st.st_size && !pic_stop) { size_t l = st.st_size - n; ssize_t k = read(d, b + n, l > 1 << 18 ? 1 << 18 : l); if (k <= 0) break; n += k; } b[n] = 0; }
   close(d); *size = n; if (b && !n) { free(b); b = NULL; } return b;
}

typedef struct { struct jpeg_error_mgr m; jmp_buf out; } jerr_t;
static void jpeg_bad(j_common_ptr c) { longjmp(((jerr_t *)c->err)->out, 1); }
static void jpeg_quiet(j_common_ptr c) { (void)c; }
static void jpeg_note(j_common_ptr c, int level) { (void)c; (void)level; }
/* The smallest size that still has 'want' pixels in all. comps: 3 gives RGB; 0 gives the file's own channels (for PDF), told in *got */
static uint8_t *jpeg_load(const uint8_t *d, size_t n, long want, int comps, int *w, int *h, int *got, int *adobe)
{
   struct jpeg_decompress_struct c; jerr_t e; uint8_t *volatile px = NULL; uint8_t *row; int den;
   c.err = jpeg_std_error(&e.m); e.m.error_exit = jpeg_bad; e.m.output_message = jpeg_quiet; e.m.emit_message = jpeg_note;
   if (setjmp(e.out)) { jpeg_destroy_decompress(&c); if (px && *h > 0) { return px; } free(px); return NULL; }      /* a cut-off file still shows what it has */
   *h = 0; jpeg_create_decompress(&c); jpeg_mem_src(&c, (unsigned char *)d, n); jpeg_read_header(&c, TRUE);
   for (den = 1; den < 8 && (long)(c.image_width / (den * 2)) * (long)(c.image_height / (den * 2)) >= want; den *= 2) {}
   c.scale_num = 1; c.scale_denom = den; if (comps == 3 && den < 8) { int m; for (m = 1; m < 8 && (double)c.image_width * m / 8 * c.image_height * m / 8 < want; m++) {} c.scale_num = m; c.scale_denom = 8; }      /* in eighths */ c.dct_method = JDCT_IFAST; c.do_fancy_upsampling = FALSE;
   if (comps == 3 && c.num_components != 4) c.out_color_space = JCS_RGB; else if (c.num_components == 4) c.out_color_space = JCS_CMYK; else if (c.num_components == 1) c.out_color_space = JCS_GRAYSCALE; else c.out_color_space = JCS_RGB;
   if (adobe) *adobe = c.saw_Adobe_marker;
   jpeg_start_decompress(&c); *w = c.output_width; if (got) *got = c.output_components;
   if ((double)c.output_width * c.output_height > 24e6 || !(px = calloc((size_t)c.output_width * c.output_components, c.output_height))) { jpeg_destroy_decompress(&c); return NULL; }
   *h = c.output_height;
   while (c.output_scanline < c.output_height && !pic_stop) { row = px + (size_t)c.output_scanline * c.output_width * c.output_components; jpeg_read_scanlines(&c, &row, 1); }
   if (c.output_scanline == c.output_height) jpeg_finish_decompress(&c); jpeg_destroy_decompress(&c);
   if (comps == 3 && c.out_color_space == JCS_CMYK) { size_t i, k = (size_t)*w * *h; uint8_t *p = px; for (i = 0; i < k; i++) { int a = p[i * 4 + 3], j; for (j = 0; j < 3; j++) p[i * 3 + j] = p[i * 4 + j] * a / 255; } }      /* photo programs store these inverted */
   return px;
}
/* what the camera wrote: which way up, and a small copy of the picture */
static unsigned ex16(const uint8_t *p, int big) { return big ? p[0] << 8 | p[1] : p[1] << 8 | p[0]; }
static unsigned ex32(const uint8_t *p, int big) { return big ? ex16(p, 1) << 16 | ex16(p + 2, 1) : ex16(p + 2, 0) << 16 | ex16(p, 0); }
static int exif(const uint8_t *d, size_t n, const uint8_t **small, size_t *small_n)
{
   size_t i = 2; int turn = 1; if (n < 4 || d[0] != 0xff || d[1] != 0xd8) return 1;
   while (i + 4 < n && d[i] == 0xff && d[i + 1] != 0xda)
   {
      size_t l = d[i + 2] << 8 | d[i + 3];
      if (d[i + 1] == 0xe1 && l > 16 && i + 2 + l <= n && !memcmp(d + i + 4, "Exif\0", 6))
      {
         const uint8_t *t = d + i + 10; size_t m = l - 8; int big = t[0] == 'M', pass; unsigned at = ex32(t + 4, big), so = 0, sn = 0;
         for (pass = 0; pass < 2 && at && at + 2 <= m; pass++)
         {
            unsigned k = ex16(t + at, big), j; if (at + 2 + k * 12 + 4 > m) break;
            for (j = 0; j < k; j++) { const uint8_t *e = t + at + 2 + j * 12; unsigned id = ex16(e, big); if (!pass && id == 0x112) turn = ex16(e + 8, big); if (pass && id == 0x201) so = ex32(e + 8, big); if (pass && id == 0x202) sn = ex32(e + 8, big); }
            at = ex32(t + at + 2 + k * 12, big);
         }
         if (small && sn && so < m && sn <= m - so) { *small = t + so; *small_n = sn; }
         return turn < 1 || turn > 8 ? 1 : turn;
      }
      i += 2 + l;
   }
   return 1;
}
static void pic_turn(pic_t *p, int how)      /* the camera's eight ways */
{
   int w = p->w, h = p->h, x, y, nw = how > 4 ? h : w, nh = how > 4 ? w : h; uint8_t *q; if (how < 2 || !(q = malloc((size_t)w * h * 3))) return;
   for (y = 0; y < nh; y++) for (x = 0; x < nw; x++)
   {
      int sx = how == 2 || how == 3 ? w - 1 - x : how == 1 || how == 4 ? x : how == 5 || how == 6 ? y : w - 1 - y, sy = how == 3 || how == 4 ? h - 1 - y : how == 2 ? y : how == 5 || how == 8 ? x : h - 1 - x;
      const uint8_t *s = p->px + ((size_t)sy * w + sx) * 3; uint8_t *d = q + ((size_t)y * nw + x) * 3; d[0] = s[0]; d[1] = s[1]; d[2] = s[2];
   }
   free(p->px); p->px = q; p->w = nw; p->h = nh;
}
static int pic_from(pic_t *p, const uint8_t *d, size_t n, long want, int quick)
{
   int k, w, h; memset(p, 0, sizeof(*p)); if (art_off) return 0;
   if (n > 4 && d[0] == 0xff && d[1] == 0xd8)
   {
      const uint8_t *s = NULL; size_t sn = 0; int turn = exif(d, n, quick ? &s : NULL, &sn);
      if (s) { p->px = jpeg_load(s, sn, want, 3, &p->w, &p->h, NULL, NULL); if (p->px && p->w < 100) pic_free(p); }
      if (!p->px) p->px = jpeg_load(d, n, want, 3, &p->w, &p->h, NULL, NULL);
      if (!p->px || p->h < 1) { pic_free(p); return 0; }
      pic_turn(p, turn); return 1;
   }
   if (!stbi_info_from_memory(d, n, &w, &h, &k) || w < 1 || h < 1 || (double)w * h > 16e6) return 0;
   if (!(p->px = stbi_load_from_memory(d, n, &p->w, &p->h, &k, k == 2 || k == 4 ? 4 : 3))) return 0;
   if (k == 2 || k == 4) { size_t i, m = (size_t)p->w * p->h; uint8_t *q = p->px; for (i = 0; i < m; i++) { int a = q[i * 4 + 3], j; for (j = 0; j < 3; j++) q[i * 3 + j] = (q[i * 4 + j] * a + 40 * (255 - a)) / 255; } }
   return 1;
}
static int pic_open(pic_t *p, const char *path, long want, int quick)
{
   size_t n; uint8_t *d = file_load(path, 48 << 20, &n); int ok; memset(p, 0, sizeof(*p)); if (!d) return 0;
   ok = pic_from(p, d, n, want, quick); free(d); return ok;
}
static inline uint16_t dither(int r, int g, int b, int x, int y)      /* 8 bits a colour to the screen's 5 or 6, spread out */
{
   int d = bayer[x & 3][y & 3]; r = (r * 249 + d * 128) >> 11; g = (g * 253 + d * 64) >> 10; b = (b * 249 + d * 128) >> 11;      /* full white stays white */
   return (r > 31 ? 31 : r) << 11 | (g > 63 ? 63 : g) << 5 | (b > 31 ? 31 : b);
}
/* The part (sx, sy, sw, sh) of a picture into the box (x, y, w, h) of the screen; averages when it gets smaller, blends when it gets larger */
static void pic_draw(const pic_t *p, float sx, float sy, float sw, float sh, int x, int y, int w, int h, float strength)
{
   int cx, cy, st = (int)(clampf(strength, 0, 1) * 256); float kx = sw / w, ky = sh / h; int small = kx > 1.01f || ky > 1.01f; if (!p->px || w < 1 || h < 1) return;
   for (cx = 0; cx < w; cx++)
   {
      uint16_t *d; float fx = sx + cx * kx; int x0 = (int)fx, x1 = (int)(fx + kx + .999f); if (x + cx < 0 || x + cx >= W) continue;
      d = fb.px + (x + cx) * H + H - 1 - y; if (x0 < 0) x0 = 0; if (x0 >= p->w) x0 = p->w - 1; if (x1 <= x0) x1 = x0 + 1; if (x1 > p->w) x1 = p->w;
      for (cy = 0; cy < h; cy++)
      {
         int r, g, b; float fy = sy + cy * ky; if (y + cy < 0 || y + cy >= H) continue;
         if (small)
         {
            int y0 = (int)fy, y1 = (int)(fy + ky + .999f), i, j; unsigned a = 0, e = 0, c = 0, n; if (y0 < 0) y0 = 0; if (y0 >= p->h) y0 = p->h - 1; if (y1 <= y0) y1 = y0 + 1; if (y1 > p->h) y1 = p->h;
            for (j = y0; j < y1; j++) { const uint8_t *s = p->px + ((size_t)j * p->w + x0) * 3; for (i = x0; i < x1; i++, s += 3) { a += s[0]; e += s[1]; c += s[2]; } }
            n = (x1 - x0) * (y1 - y0); r = a / n; g = e / n; b = c / n;
         }
         else
         {
            float gx = clampf(fx + kx / 2 - .5f, 0, p->w - 1), gy = clampf(fy + ky / 2 - .5f, 0, p->h - 1); int ix = (int)gx, iy = (int)gy, ax = (int)((gx - ix) * 256), ay = (int)((gy - iy) * 256), dx = ix + 1 < p->w ? 3 : 0; size_t dy = iy + 1 < p->h ? (size_t)p->w * 3 : 0;
            const uint8_t *s = p->px + ((size_t)iy * p->w + ix) * 3;
#define MIX(k) (((s[k] * (256 - ax) + s[dx + k] * ax) * (256 - ay) + (s[dy + k] * (256 - ax) + s[dy + dx + k] * ax) * ay) >> 16)
            r = MIX(0); g = MIX(1); b = MIX(2);
         }
         if (st >= 256) d[-cy] = dither(r, g, b, x + cx, y + cy);
         else { uint32_t v = st >> 3, o = (d[-cy] | (uint32_t)d[-cy] << 16) & 0x07e0f81f, k = dither(r, g, b, x + cx, y + cy); k = (k | k << 16) & 0x07e0f81f; o = ((o * (32 - v) + k * v) >> 5) & 0x07e0f81f; d[-cy] = o | o >> 16; }
      }
   }
}
static void pic_fit(const pic_t *p, int w, int h, int *fw, int *fh) { float k = (float)w / p->w; if (p->h * k > h) k = (float)h / p->h; *fw = (int)(p->w * k + .5f); *fh = (int)(p->h * k + .5f); if (*fw < 1) *fw = 1; if (*fh < 1) *fh = 1; }
static void pic_cover(const pic_t *p, int x, int y, int w, int h, float strength)      /* fills the box, cutting off what sticks out */
{
   float k = (float)w / p->w, sw, sh; if (p->h * k < h) k = (float)h / p->h; sw = w / k; sh = h / k; pic_draw(p, (p->w - sw) / 2, (p->h - sh) / 2, sw, sh, x, y, w, h, strength);
}

/* ---- pictures that must move smoothly: already on their side like the screen's memory (column by column, bottom to top), 0x00RRGGBB */
typedef struct { int w, h; uint32_t *px; } side_t;
static void side_free(side_t *s) { free(s->px); memset(s, 0, sizeof(*s)); }
static int side_from(side_t *s, const pic_t *p, int w, int h)      /* the whole picture at w x h: the same size, or smaller */
{
   int x, y, i, j; int *from; uint32_t *sum; memset(s, 0, sizeof(*s)); if (w < 1 || h < 1 || !p->px || !(s->px = malloc((size_t)w * h * 4))) return 0; s->w = w; s->h = h;
   if (w == p->w && h == p->h)
   {
      int b; for (b = 0; b < w; b += 16) for (y = 0; y < h; y++) { const uint8_t *q = p->px + ((size_t)y * w + b) * 3; uint32_t *d = s->px + (size_t)b * h + h - 1 - y; for (x = b; x < b + 16 && x < w; x++, q += 3, d += h) *d = q[0] << 16 | q[1] << 8 | q[2]; }
      return 1;
   }
   from = malloc((w + 1) * sizeof(int)); sum = malloc(w * 3 * sizeof(uint32_t)); if (!from || !sum) { free(from); free(sum); side_free(s); return 0; }
   for (x = 0; x <= w; x++) from[x] = (int)((int64_t)x * p->w / w);
   for (y = 0; y < h; y++)
   {
      int y0 = (int)((int64_t)y * p->h / h), y1 = (int)((int64_t)(y + 1) * p->h / h); uint32_t *d = s->px + h - 1 - y; if (y1 <= y0) y1 = y0 + 1; memset(sum, 0, w * 3 * sizeof(uint32_t));
      for (j = y0; j < y1; j++) { const uint8_t *row = p->px + (size_t)j * p->w * 3; uint32_t *t = sum; for (x = 0; x < w; x++, t += 3) { const uint8_t *q = row + from[x] * 3; int n = from[x + 1] - from[x]; if (n < 1) n = 1; for (i = 0; i < n; i++, q += 3) { t[0] += q[0]; t[1] += q[1]; t[2] += q[2]; } } }
      for (x = 0; x < w; x++, d += h) { int n = from[x + 1] - from[x]; uint32_t *t = sum + x * 3; if (n < 1) n = 1; n *= y1 - y0; *d = t[0] / n << 16 | t[1] / n << 8 | t[2] / n; }
   }
   free(from); free(sum); return 1;
}
/* 8 bits a colour to the screen's 5 or 6, spread out. t: 0..15 */
static inline uint16_t side_ink(uint32_t rb, uint32_t g, unsigned t) { rb = rb - (rb >> 5 & 0x070007) + (t >> 1) * 0x10001; g = g - (g >> 6) + (t >> 2); return (rb >> 8 & 0xf800) | (g << 3 & 0x7e0) | (rb >> 3 & 0x1f); }
/* The part of the picture that starts at (l, u), 'step' of its points for each point of the screen, into the box (dx, dy, dw, dh). Whole numbers only in the loop.
 * quick: blends in one direction only, for pictures that are moving */
static void side_draw(const side_t *s, float l, float u, float step, int dx, int dy, int dw, int dh, int quick)
{
   static uint16_t at[H]; static uint8_t part[H]; int x, k, plain = fabsf(step - 1) < 1e-4f && fabsf(l - roundf(l)) < .01f && fabsf(u - roundf(u)) < .01f;
   if (!s->px || dw < 1 || dh < 1 || dx < 0 || dy < 0 || dx + dw > W || dy + dh > H) return;
   for (k = 0; k < dh; k++) { float y = clampf(s->h - 1 - (u + (dh - 1 - k + .5f) * step - .5f), 0, s->h - 1); int i = (int)y; if (i > s->h - 2) i = s->h > 1 ? s->h - 2 : 0; at[k] = i; part[k] = (uint8_t)clampf((y - i) * 256, 0, 255); }
   for (x = 0; x < dw; x++)
   {
      float gx = clampf(l + (x + .5f) * step - .5f, 0, s->w - 1); int ix = (int)gx; unsigned fx = (unsigned)((gx - ix) * 256); const uint32_t *a = s->px + (size_t)ix * s->h, *b = ix + 1 < s->w ? a + s->h : a; uint16_t *d = fb.px + (dx + x) * H + H - dy - dh; uint8_t t[4];
      for (k = 0; k < 4; k++) t[k] = bayer[(dx + x) & 3][(dy + dh - 1 - k) & 3];
      if (plain && dh <= s->h) { int o = s->h - (int)roundf(u) - dh; a += o < 0 ? 0 : o; for (k = 0; k < dh; k++) d[k] = side_ink(a[k] & 0xff00ff, a[k] >> 8 & 255, t[k & 3]); continue; }
      if (quick && s->h > 1)
      {
         if (fx > 127) a = b;
         for (k = 0; k < dh; k++) { const uint32_t *p = a + at[k]; uint32_t v0 = p[0], v1 = p[1], f = part[k], r0 = v0 & 0xff00ff, g0 = v0 >> 8 & 255; r0 = ((r0 << 8) + ((v1 & 0xff00ff) - r0) * f) >> 8 & 0xff00ff; g0 = ((g0 << 8) + ((v1 >> 8 & 255) - g0) * f) >> 8 & 255; d[k] = side_ink(r0, g0, t[k & 3]); }
         continue;
      }
      if (s->h < 2) { for (k = 0; k < dh; k++) d[k] = side_ink(*a & 0xff00ff, *a >> 8 & 255, t[k & 3]); continue; }
      for (k = 0; k < dh; k++)
      {
         const uint32_t *p = a + at[k], *q = b + at[k]; unsigned fy = part[k]; uint32_t r0 = p[0] & 0xff00ff, r1 = p[1] & 0xff00ff, g0 = p[0] >> 8 & 255, g1 = p[1] >> 8 & 255, q0 = q[0] & 0xff00ff, q1 = q[1] & 0xff00ff, h0 = q[0] >> 8 & 255, h1 = q[1] >> 8 & 255;
#define BLEND(a, b, f) (((a) << 8) + ((b) - (a)) * (f)) >> 8
         r0 = BLEND(r0, r1, fy) & 0xff00ff; q0 = BLEND(q0, q1, fy) & 0xff00ff; r0 = BLEND(r0, q0, fx) & 0xff00ff; g0 = BLEND(g0, g1, fy) & 255; h0 = BLEND(h0, h1, fy) & 255; g0 = BLEND(g0, h0, fx) & 255;
#undef BLEND
         d[k] = side_ink(r0, g0, t[k & 3]);
      }
   }
}
/* a small copy to keep next to a big picture */
static int jpeg_save(const pic_t *p, const char *path)
{
   struct jpeg_compress_struct c; jerr_t e; FILE *volatile h = fopen(path, "wb"); int ok; if (!h) return 0; memset(&c, 0, sizeof(c));
   c.err = jpeg_std_error(&e.m); e.m.error_exit = jpeg_bad; e.m.output_message = jpeg_quiet; e.m.emit_message = jpeg_note;
   if (setjmp(e.out)) { jpeg_destroy_compress(&c); fclose(h); unlink(path); return 0; }
   jpeg_create_compress(&c); jpeg_stdio_dest(&c, h); c.image_width = p->w; c.image_height = p->h; c.input_components = 3; c.in_color_space = JCS_RGB; jpeg_set_defaults(&c); jpeg_set_quality(&c, 88, TRUE); c.dct_method = JDCT_IFAST;
   jpeg_start_compress(&c, TRUE); while (c.next_scanline < c.image_height) { uint8_t *row = p->px + (size_t)c.next_scanline * p->w * 3; jpeg_write_scanlines(&c, &row, 1); } jpeg_finish_compress(&c); jpeg_destroy_compress(&c);
   ok = !fflush(h) && !fsync(fileno(h)); if (fclose(h)) ok = 0; if (!ok) unlink(path); return ok;
}
