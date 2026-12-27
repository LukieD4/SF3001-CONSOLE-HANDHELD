/* text.c : the page a book is drawn on (upright or on its side), smooth letters of any size, and ZIP files */
#include <ft2build.h>
#include FT_FREETYPE_H
#include FT_OUTLINE_H
#include FT_TRUETYPE_IDS_H
#include FT_TYPE1_TABLES_H
#include FT_CID_H
#include FT_GLYPH_H
#include FT_STROKER_H
#include FT_XFREE86_H
#include <zlib.h>
static int page_up;      /* 1: the console is held upright, D-pad below */
static int PW(void) { return page_up ? H : W; }
static int PH(void) { return page_up ? W : H; }
static inline uint16_t *spot_at(int x, int y) { return page_up ? fb.px + (W - 1 - y) * H + H - 1 - x : fb.px + x * H + H - 1 - y; }
static uint16_t rgb565(int r, int g, int b) { return (r >> 3) << 11 | (g >> 2) << 5 | b >> 3; }
static void page_fill(int x, int y, int w, int h, uint16_t c)
{
   int i, j; if (x < 0) { w += x; x = 0; } if (y < 0) { h += y; y = 0; } if (x + w > PW()) w = PW() - x; if (y + h > PH()) h = PH() - y; if (w < 1 || h < 1) return;
   if (page_up) for (j = 0; j < h; j++) { uint16_t *d = spot_at(x, y + j); for (i = 0; i < w; i++) d[-i] = c; } else for (i = 0; i < w; i++) { uint16_t *d = spot_at(x + i, y); for (j = 0; j < h; j++) d[-j] = c; }
}
static FT_Library ft; enum { SERIF, SERIF_BOLD, SERIF_ITALIC, SANS, SANS_BOLD, MONO, FACES }; static FT_Face faces[FACES], far_face;
static FT_Face far(void) { static int tried; if (!tried) { tried = 1; if (FT_New_Face(ft, CARD "cubegm/font.ttf", 0, &far_face)) far_face = NULL; } return far_face; }      /* the original menu's font, for Chinese */
static FT_Face far_two; static FT_Face far_kr(void) { static int tried; if (!tried) { tried = 1; if (FT_New_Face(ft, CARD "cubegm/Arial_kr.ttf", 0, &far_two)) far_two = NULL; } return far_two; }      /* and Korean */
static int fonts_open(void)
{
   static const char *const n[] = { "DejaVuSerif", "DejaVuSerif-Bold", "DejaVuSerif-Italic", "DejaVuSans", "DejaVuSans-Bold", "DejaVuSansMono" }; int i, k = 0; if (ft) return faces[SANS] != NULL; if (FT_Init_FreeType(&ft)) return 0;
   for (i = 0; i < FACES; i++) { char p[160]; snprintf(p, sizeof(p), MINE "fonts/%s.ttf", n[i]); if (FT_New_Face(ft, p, 0, &faces[i])) { faces[i] = NULL; fprintf(stderr, "[media] font %s is missing\n", n[i]); } else k++; }
   for (i = 0; i < FACES; i++) if (!faces[i]) faces[i] = faces[SANS] ? faces[SANS] : faces[SERIF]; return k > 0 && faces[SANS] != NULL;
}
typedef struct { uint32_t key; int16_t w, h, x, y; uint16_t adv; uint8_t *m; } glyph_t;      /* adv in 1/64 */
static glyph_t *glyphs; static int glyph_n;
#define GLYPHS 4096
static void glyphs_clear(void) { int i; if (glyphs) for (i = 0; i < GLYPHS; i++) free(glyphs[i].m); free(glyphs); glyphs = NULL; glyph_n = 0; }
static const glyph_t *glyph(int face, int size, unsigned c)
{
   static const glyph_t none; uint32_t key = (c & 0x1fffff) | (uint32_t)face << 21 | (uint32_t)size << 24, i; glyph_t *g; FT_Face f = faces[face]; unsigned id; FT_GlyphSlot s;
   if (glyph_n > GLYPHS * 3 / 4) glyphs_clear();
   if (!glyphs && !(glyphs = calloc(GLYPHS, sizeof(glyph_t)))) return &none;
   for (i = key * 2654435761u >> 20; glyphs[i].key; i = (i + 1) & (GLYPHS - 1)) if (glyphs[i].key == key) return &glyphs[i];
   g = &glyphs[i]; g->key = key; glyph_n++; if (!(id = FT_Get_Char_Index(f, c)) && f != faces[SANS] && FT_Get_Char_Index(faces[SANS], c)) { f = faces[SANS]; id = FT_Get_Char_Index(f, c); }
   if (!id && c > 255 && far() && FT_Get_Char_Index(far_face, c)) { f = far_face; id = FT_Get_Char_Index(f, c); }
   if (!id && c > 255 && far_kr() && FT_Get_Char_Index(far_kr(), c)) { f = far_kr(); id = FT_Get_Char_Index(f, c); }
   FT_Set_Pixel_Sizes(f, 0, size); if (FT_Load_Glyph(f, id, FT_LOAD_TARGET_LIGHT) || FT_Render_Glyph(f->glyph, FT_RENDER_MODE_NORMAL)) return g;
   s = f->glyph; g->adv = s->advance.x; g->w = s->bitmap.width; g->h = s->bitmap.rows; g->x = s->bitmap_left; g->y = s->bitmap_top - (far_face && f == far_face ? size * 3 / 20 : far_two && f == far_two ? (size + 4) / 10 : 0);      /* those two stand too high */
   if (g->w && g->h && (g->m = malloc(g->w * g->h))) { int y; for (y = 0; y < g->h; y++) memcpy(g->m + y * g->w, s->bitmap.buffer + y * s->bitmap.pitch, g->w); } else g->w = g->h = 0;
   return g;
}
static void glyph_put(const glyph_t *g, int x, int y, uint16_t ink)      /* y: the line the letters stand on */
{
   int i, j, step = page_up ? -1 : H, pw = PW(), ph = PH(); uint32_t k = (ink | (uint32_t)ink << 16) & 0x07e0f81f; x += g->x; y -= g->y;
   for (j = 0; j < g->h; j++) { const uint8_t *m = g->m + j * g->w; uint16_t *d; if (y + j < 0 || y + j >= ph) continue; d = spot_at(x < 0 ? 0 : x, y + j); for (i = x < 0 ? -x : 0; i < g->w && x + i < pw; i++, d += step) { uint32_t v = (m[i] + 4) >> 3, b; if (!v) continue; b = (*d | (uint32_t)*d << 16) & 0x07e0f81f; b = ((b * (32 - v) + k * v) >> 5) & 0x07e0f81f; *d = b | b >> 16; } }
}
static unsigned utf8(const char **s) { const uint8_t *p = (const uint8_t *)*s; unsigned c = *p++; if (c >= 0xc0) { int n = c >= 0xf0 ? 3 : c >= 0xe0 ? 2 : 1; c &= 0x3f >> n; while (n-- && (*p & 0xc0) == 0x80) c = c << 6 | (*p++ & 0x3f); } *s = (const char *)p; return c; }
static int page_width(int face, int size, const char *s) { int w = 0; while (*s) w += glyph(face, size, utf8(&s))->adv; return w >> 6; }
static int page_text(int face, int size, const char *s, int x, int y, uint16_t ink, int limit)
{
   int at = x << 6, end = limit ? (x + limit) << 6 : 1 << 30, dots = glyph(face, size, 0x2026)->adv; if (limit && page_width(face, size, s) > limit) end -= dots; else end = 1 << 30;
   while (*s) { const glyph_t *g = glyph(face, size, utf8(&s)); if (at + g->adv > end) { g = glyph(face, size, 0x2026); glyph_put(g, at >> 6, y, ink); at += g->adv; break; } if (g->w) glyph_put(g, (at + 32) >> 6, y, ink); at += g->adv; }
   return at >> 6;
}
static void page_pic(const pic_t *p, int x, int y, int w, int h)
{
   int i, j, a, b; for (j = 0; j < h; j++) for (i = 0; i < w; i++)
   {
      int x0 = (long long)i * p->w / w, x1 = (long long)(i + 1) * p->w / w, y0 = (long long)j * p->h / h, y1 = (long long)(j + 1) * p->h / h, n, r = 0, g = 0, l = 0; if (x + i < 0 || y + j < 0 || x + i >= PW() || y + j >= PH()) continue;
      if (x1 <= x0) x1 = x0 + 1; if (y1 <= y0) y1 = y0 + 1; n = (x1 - x0) * (y1 - y0); for (b = y0; b < y1; b++) for (a = x0; a < x1; a++) { const uint8_t *s = p->px + ((size_t)b * p->w + a) * 3; r += s[0]; g += s[1]; l += s[2]; }
      *spot_at(x + i, y + j) = dither(r / n, g / n, l / n, x + i, y + j);
   }
}

/* ---- ZIP */
typedef struct { char *name; uint32_t at, packed, size; int how; } zfile_t; typedef struct { view_t v; zfile_t *f; int n; } zip_t;
static unsigned le16(const uint8_t *p) { return p[0] | p[1] << 8; }
static int zip_open(zip_t *z, const char *path)
{
   size_t i, at; int k, n; const uint8_t *b; memset(z, 0, sizeof(*z)); if (!view_open(&z->v, path)) return 0; b = z->v.d; if (z->v.n < 22) return 0;
   for (i = z->v.n - 22; memcmp(b + i, "PK\5\6", 4); i--) if (!i || z->v.n - i > 66000) return 0;
   n = le16(b + i + 10); at = le32(b + i + 16); if (!(z->f = calloc(n + 1, sizeof(zfile_t)))) return 0;
   for (k = 0; k < n && at + 46 <= z->v.n && !memcmp(b + at, "PK\1\2", 4); k++) { zfile_t *f = &z->f[z->n]; int l = le16(b + at + 28); if (at + 46 + l > z->v.n) break; f->how = le16(b + at + 10); f->packed = le32(b + at + 20); f->size = le32(b + at + 24); f->at = le32(b + at + 42); if ((f->name = malloc(l + 1))) { memcpy(f->name, b + at + 46, l); f->name[l] = 0; z->n++; } at += 46 + l + le16(b + at + 30) + le16(b + at + 32); }
   return z->n > 0;
}
static void zip_close(zip_t *z) { int i; for (i = 0; i < z->n; i++) free(z->f[i].name); free(z->f); view_close(&z->v); memset(z, 0, sizeof(*z)); }
static int zip_find(const zip_t *z, const char *name) { int i; for (i = 0; i < z->n; i++) if (!strcmp(z->f[i].name, name)) return i; for (i = 0; i < z->n; i++) if (!strcasecmp(z->f[i].name, name)) return i; return -1; }
static uint8_t *zip_load(const zip_t *z, int i, size_t *size)
{
   const zfile_t *f = &z->f[i]; const uint8_t *b = z->v.d; size_t at = f->at; uint8_t *o; z_stream s; *size = 0; if (at + 30 > z->v.n || f->size > 40 << 20) return NULL; at += 30 + le16(b + at + 26) + le16(b + at + 28); if (at > z->v.n || f->packed > z->v.n - at || !(o = malloc(f->size + 1))) return NULL;
   if (!f->how) { size_t n = f->size < f->packed ? f->size : f->packed; memcpy(o, b + at, n); *size = n; }
   else { memset(&s, 0, sizeof(s)); if (f->how != 8 || inflateInit2(&s, -15) != Z_OK) { free(o); return NULL; } s.next_in = (uint8_t *)b + at; s.avail_in = f->packed; s.next_out = o; s.avail_out = f->size; inflate(&s, Z_FINISH); *size = f->size - s.avail_out; inflateEnd(&s); }
   o[*size] = 0; return o;
}
