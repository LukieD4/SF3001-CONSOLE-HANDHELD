/* pdf_font.c : which letter a code stands for, how wide it is, and its shape. FreeType reads the letters themselves */
typedef struct { uint32_t lo, hi, to; int bytes; } range_t;
typedef struct { range_t *r; int n, room, two; } cmap_t;      /* two: codes are two bytes long */
typedef struct
{
   obj *dict, *res, *procs; FT_Face f; uint8_t *file; int wide, three, stand_in, identity; float bold; mat_t m;
   int gid[256]; float w[256]; const char *name[256];
   cmap_t codes, words; uint8_t *cid2gid; size_t ncid; uint16_t *cidmap; int ncidmap; float *cw; int ncw; float dw;
} font_t;
#define FONTS_KEPT 400
static font_t *fonts[FONTS_KEPT]; static int nfonts;
typedef struct { font_t *f; int gid; float a, b, c, d; int sub; int16_t x, y, w, h; uint8_t *m; } shape_t;
#define SHAPES 2048
static shape_t *shapes;
static void shapes_clear(void) { int i; if (shapes) for (i = 0; i < SHAPES; i++) free(shapes[i].m); free(shapes); shapes = NULL; }
static void font_free(font_t *f) { if (f->f) FT_Done_Face(f->f); free(f->file); free(f->codes.r); free(f->words.r); free(f->cid2gid); free(f->cidmap); free(f->cw); free(f); }
static void fonts_clear(void) { while (nfonts) font_free(fonts[--nfonts]); shapes_clear(); }
static int name_code(const char *n)      /* "eacute" -> 233 */
{
   int lo = 0, hi = GNAMES - 1; char b[64]; const char *dot; if (!n || !*n) return 0; if ((dot = strchr(n, '.')) && dot > n && dot - n < 60) { snprintf(b, sizeof(b), "%.*s", (int)(dot - n), n); n = b; }
   while (lo <= hi) { int m = (lo + hi) / 2, c = strcmp(n, gname[m].n); if (!c) return gname[m].u; if (c < 0) hi = m - 1; else lo = m + 1; }
   if (!strncmp(n, "uni", 3) && strlen(n) >= 7) return (int)strtol(n + 3, NULL, 16); if (*n == 'u' && isxdigit((uint8_t)n[1])) return (int)strtol(n + 1, NULL, 16); return 0;
}
static uint32_t code_of(const obj *o) { uint32_t v = 0; int i; for (i = 0; i < o->n && i < 4; i++) v = v << 8 | (uint8_t)o->s[i]; return v; }
static void range_add(cmap_t *c, uint32_t lo, uint32_t hi, uint32_t to, int bytes) { if (c->n == c->room) { void *q = realloc(c->r, (c->room = c->room ? c->room * 2 : 128) * sizeof(range_t)); if (!q) return; c->r = q; } c->r[c->n].lo = lo; c->r[c->n].hi = hi; c->r[c->n].to = to; c->r[c->n++].bytes = bytes; }
static uint32_t word_of(const obj *o) { uint32_t v = o->n >= 2 ? (uint8_t)o->s[0] << 8 | (uint8_t)o->s[1] : o->n ? (uint8_t)o->s[0] : 0; if (v >= 0xd800 && v < 0xdc00 && o->n >= 4) v = 0x10000 + ((v & 0x3ff) << 10) + (((uint8_t)o->s[2] << 8 | (uint8_t)o->s[3]) & 0x3ff); return v; }
static void cmap_read(cmap_t *c, obj *s)
{
   size_t n; uint8_t *d = data_of(s, &n, NULL, NULL); arena_t *m = NULL; lex_t l; obj *q[4096], *o; int k = 0, i; if (!d) return; l.p = d; l.e = d + n; l.m = &m; l.refs = 0;
   while ((o = lex_obj(&l, 0)))
   {
      if (o->t != O_OP) { if (k < 4096) q[k++] = o; continue; }
      if (!strcmp(o->s, "endcodespacerange")) { for (i = 0; i + 1 < k; i += 2) if (q[i]->t == O_STR && q[i]->n > 1) c->two = 1; }
      else if (!strcmp(o->s, "endbfchar")) { for (i = 0; i + 1 < k; i += 2) if (q[i]->t == O_STR && q[i + 1]->t == O_STR) { uint32_t v = code_of(q[i]); range_add(c, v, v, word_of(q[i + 1]), q[i]->n); } }
      else if (!strcmp(o->s, "endbfrange")) { for (i = 0; i + 2 < k; i += 3) if (q[i]->t == O_STR && q[i + 1]->t == O_STR) { uint32_t a = code_of(q[i]), b = code_of(q[i + 1]); if (q[i + 2]->t == O_STR) range_add(c, a, b, word_of(q[i + 2]), q[i]->n); else if (q[i + 2]->t == O_ARR) { int j; for (j = 0; j < q[i + 2]->n && a + j <= b; j++) if (q[i + 2]->a[j]->t == O_STR) range_add(c, a + j, a + j, word_of(q[i + 2]->a[j]), q[i]->n); } } }
      else if (!strcmp(o->s, "endcidchar")) { for (i = 0; i + 1 < k; i += 2) if (q[i]->t == O_STR) { uint32_t v = code_of(q[i]); range_add(c, v, v, (uint32_t)q[i + 1]->v, q[i]->n); } } else if (!strcmp(o->s, "endcidrange")) { for (i = 0; i + 2 < k; i += 3) if (q[i]->t == O_STR && q[i + 1]->t == O_STR) range_add(c, code_of(q[i]), code_of(q[i + 1]), (uint32_t)q[i + 2]->v, q[i]->n); }
      k = 0; arena_reset(&m);
   }
   arena_free(&m); free(d);
}
static int cmap_find(const cmap_t *c, uint32_t v, uint32_t *to) { int i; for (i = 0; i < c->n; i++) if (v >= c->r[i].lo && v <= c->r[i].hi) { *to = c->r[i].to + v - c->r[i].lo; return 1; } return 0; }
/* widths of the classic letters 32..126, for files that rely on them without saying so */
static const short wide_sans[] = { 278,278,355,556,556,889,667,191,333,333,389,584,278,333,278,278,556,556,556,556,556,556,556,556,556,556,278,278,584,584,584,556,1015,667,667,722,722,667,611,778,722,278,500,667,556,833,722,778,667,778,722,667,611,722,667,944,667,667,611,278,278,278,469,556,333,556,556,500,556,556,278,556,556,222,222,500,222,833,556,556,556,556,333,500,278,556,500,722,500,500,500,334,260,334,584 },
   wide_sansb[] = { 278,333,474,556,556,889,722,238,333,333,389,584,278,333,278,278,556,556,556,556,556,556,556,556,556,556,333,333,584,584,584,611,975,722,722,722,722,667,611,778,722,278,556,722,611,833,722,778,667,778,722,667,611,722,667,944,667,667,611,333,278,333,584,556,333,556,611,556,611,556,333,611,611,278,278,556,278,889,611,611,611,611,389,556,333,611,556,778,556,556,500,389,280,389,584 },
   wide_serif[] = { 250,333,408,500,500,833,778,180,333,333,500,564,250,333,250,278,500,500,500,500,500,500,500,500,500,500,278,278,564,564,564,444,921,722,667,667,722,611,556,722,722,333,389,722,611,889,722,722,556,722,667,556,611,722,722,944,722,722,611,333,278,333,469,500,333,444,500,444,500,444,333,500,500,278,278,500,278,778,500,500,500,500,333,389,278,500,500,722,500,500,444,480,200,480,541 },
   wide_serifb[] = { 250,333,555,500,500,1000,833,278,333,333,500,570,250,333,250,278,500,500,500,500,500,500,500,500,500,500,333,333,570,570,570,500,930,722,667,722,722,667,611,778,778,389,500,778,667,944,722,778,611,778,722,556,667,722,722,1000,722,722,667,333,278,333,581,500,333,500,556,444,556,444,333,500,556,278,333,556,278,833,556,500,556,556,444,389,333,556,500,722,500,500,444,394,220,394,520 };
static FT_Face stand_in(const char *n, int flags, int *mono, int *serif, int *bold)
{
   static const char *const file[] = { "DejaVuSerif", "DejaVuSerif-Bold", "DejaVuSerif-Italic", "DejaVuSans", "DejaVuSans-Bold", "DejaVuSansMono" }; char p[160]; FT_Face f = NULL; int k, it;
   *bold = strcasestr(n, "bold") || strcasestr(n, "black") || strcasestr(n, "heavy") || flags & 1 << 18; it = strcasestr(n, "ital") || strcasestr(n, "obli") || flags & 64; *mono = strcasestr(n, "courier") || strcasestr(n, "mono") || strcasestr(n, "consol") || flags & 1;
   *serif = !*mono && (strcasestr(n, "times") || strcasestr(n, "roman") || strcasestr(n, "serif") || strcasestr(n, "georgia") || strcasestr(n, "garamond") || strcasestr(n, "palat") || strcasestr(n, "book") || strcasestr(n, "cambria") || (flags & 2 && !strcasestr(n, "arial") && !strcasestr(n, "helv")));
   if (strcasestr(n, "sans")) *serif = 0; k = *mono ? 5 : *serif ? *bold ? 1 : it ? 2 : 0 : *bold ? 4 : 3; snprintf(p, sizeof(p), MINE "fonts/%s.ttf", file[k]); if (FT_New_Face(pg.ft, p, 0, &f)) return NULL; return f;
}
static int pick_map(FT_Face f, int plat, int enc) { int i; for (i = 0; i < f->num_charmaps; i++) if (f->charmaps[i]->platform_id == plat && f->charmaps[i]->encoding_id == enc) { FT_Set_Charmap(f, f->charmaps[i]); return 1; } return 0; }
static void font_simple(font_t *f, obj *d, const char *sub, int flags, int mono, int serif, int bold)
{
   obj *e = get(d, "Encoding"), *df = get(e, "Differences"), *w = get(d, "Widths"); const char *bn = e->t == O_NAME ? e->s : get(e, "BaseEncoding")->t == O_NAME ? get(e, "BaseEncoding")->s : NULL; const int16_t *t = NULL; int i, c, first = (int)number(get(d, "FirstChar"), 0), tt = !strcmp(sub, "TrueType"), symbol = flags & 4 && !f->stand_in; const char *fname = get(d, "BaseFont")->t == O_NAME ? get(d, "BaseFont")->s : "";
   if (bn) t = !strcmp(bn, "WinAnsiEncoding") ? enc_win : !strcmp(bn, "MacRomanEncoding") ? enc_mac : !strcmp(bn, "StandardEncoding") ? enc_std : NULL; if (!t && (f->stand_in || (tt && !symbol))) t = tt ? enc_win : enc_std;
   for (i = 0; i < 256; i++) f->name[i] = t && t[i] >= 0 ? gname[t[i]].n : NULL; for (i = c = 0; i < df->n; i++) { obj *o = item(df, i); if (o->t == O_NUM) c = (int)o->v; else if (o->t == O_NAME && c >= 0 && c < 256) f->name[c++] = o->s; }
   if (f->stand_in && !strcasecmp(fname, "Symbol")) { static const char *const gr[] = { "a", "alpha", "b", "beta", "c", "chi", "d", "delta", "e", "epsilon", "f", "phi", "g", "gamma", "h", "eta", "i", "iota", "k", "kappa", "l", "lambda", "m", "mu", "n", "nu", "p", "pi", "q", "theta", "r", "rho", "s", "sigma", "t", "tau", "u", "upsilon", "w", "omega", "x", "xi", "y", "psi", "z", "zeta", "D", "Delta", "G", "Gamma", "L", "Lambda", "P", "Pi", "S", "Sigma", "W", "Omega", "F", "Phi", "Q", "Theta", "Y", "Psi" }; unsigned k; for (k = 0; k < sizeof(gr) / sizeof(*gr); k += 2) f->name[(uint8_t)*gr[k]] = gr[k + 1]; f->name[183] = "bullet"; }
   if (f->stand_in && strcasestr(fname, "Dingbats")) for (i = 33; i < 255; i++) f->name[i] = i == 'l' || i == 'n' || i == 183 ? "bullet" : i == '4' || i == '3' ? "uni2713" : "bullet";
   if (f->f)
   {
      int uni = !FT_Select_Charmap(f->f, FT_ENCODING_UNICODE), has31; FT_CharMap own = NULL; for (i = 0; i < f->f->num_charmaps; i++) if (f->f->charmaps[i]->platform_id == 7 && (!own || f->f->charmaps[i]->encoding_id == 2)) own = f->f->charmaps[i];
      has31 = tt && pick_map(f->f, 3, 1);
      for (i = 0; i < 256; i++)
      {
         int g = 0, u; const char *n = f->name[i];
         if (tt && !f->stand_in)
         {
            if (symbol || !n) { if (pick_map(f->f, 3, 0)) { g = FT_Get_Char_Index(f->f, i); if (!g) g = FT_Get_Char_Index(f->f, 0xf000 + i); if (!g) g = FT_Get_Char_Index(f->f, 0xf100 + i); } if (!g && pick_map(f->f, 1, 0)) g = FT_Get_Char_Index(f->f, i); if (g) { f->gid[i] = g; continue; } }
            if (n) { u = name_code(n); if (has31) { pick_map(f->f, 3, 1); g = FT_Get_Char_Index(f->f, u); } if (!g && FT_HAS_GLYPH_NAMES(f->f)) g = FT_Get_Name_Index(f->f, (FT_String *)n); if (!g && pick_map(f->f, 1, 0)) { int k; for (k = 0; k < 256; k++) if (enc_mac[k] >= 0 && gname[enc_mac[k]].u == u) { g = FT_Get_Char_Index(f->f, k); break; } } if (!g && *n == 'g' && isdigit((uint8_t)n[1])) g = atoi(n + 1); }
            if (!g && has31) { pick_map(f->f, 3, 1); g = FT_Get_Char_Index(f->f, i); } if (!g && f->f->num_charmaps) { FT_Set_Charmap(f->f, f->f->charmaps[0]); g = FT_Get_Char_Index(f->f, i); }
         }
         else
         {
            if (n) { if (!f->stand_in && FT_HAS_GLYPH_NAMES(f->f)) g = FT_Get_Name_Index(f->f, (FT_String *)n); if (!g && uni && (u = name_code(n))) { FT_Select_Charmap(f->f, FT_ENCODING_UNICODE); g = FT_Get_Char_Index(f->f, u); if (!g && f->stand_in && u == 0x2212) g = FT_Get_Char_Index(f->f, '-'); } }
            else if (own) { FT_Set_Charmap(f->f, own); g = FT_Get_Char_Index(f->f, i); }
         }
         f->gid[i] = g;
      }
   }
   for (i = 0; i < 256; i++)
   {
      if (w->t == O_ARR && i >= first && i - first < w->n) f->w[i] = item(w, i - first)->v / 1000; else if (w->t == O_ARR) f->w[i] = number(get(get(d, "FontDescriptor"), "MissingWidth"), 0) / 1000;
      else if (mono) f->w[i] = .6f; else { int u = f->name[i] ? name_code(f->name[i]) : i; const short *q = serif ? bold ? wide_serifb : wide_serif : bold ? wide_sansb : wide_sans; f->w[i] = u >= 32 && u < 127 ? q[u - 32] / 1000.f : u == 0x2019 || u == 0x2018 ? serif ? .333f : .222f : u == 0x201c || u == 0x201d ? serif ? .444f : .333f : u == 0x2014 ? 1 : u == 0x2022 ? .35f : serif ? .5f : .556f; }
   }
}
static void font_wide(font_t *f, obj *d, obj *k, int flags)
{
   obj *e = get(d, "Encoding"), *w = get(k, "W"), *m = get(k, "CIDToGIDMap"); int i, j; f->wide = 1; f->dw = number(get(k, "DW"), 1000) / 1000; (void)flags;
   if (e->t == O_STREAM) { cmap_read(&f->codes, e); f->codes.two = f->codes.two || !f->codes.n; } else { f->codes.two = 1; f->identity = 1; }
   if (m->t == O_STREAM) f->cid2gid = data_of(m, &f->ncid, NULL, NULL);
   for (i = 0; i < w->n; )
   {
      int a = (int)item(w, i)->v, b; obj *o = item(w, i + 1); if (o->t == O_ARR) { b = a + o->n - 1; i += 2; } else { b = (int)o->v; i += 3; } if (a < 0 || b < a || b > 65535) continue;
      if (b >= f->ncw) { float *q = realloc(f->cw, (b + 256) * sizeof(float)); if (!q) break; for (j = f->ncw; j < b + 256; j++) q[j] = -1; f->cw = q; f->ncw = b + 256; } for (j = a; j <= b; j++) f->cw[j] = (o->t == O_ARR ? item(o, j - a)->v : item(w, i - 1)->v) / 1000;
   }
   if (f->stand_in) return;
   if (f->f && FT_IS_CID_KEYED(f->f) && FT_IS_SFNT(f->f)) {      /* a bare CFF is asked by CID, FreeType looks it up itself */
      int n = f->f->num_glyphs; f->ncidmap = 65536; if ((f->cidmap = calloc(65536, 2))) for (i = 0; i < n; i++) { FT_UInt c = 0; if (!FT_Get_CID_From_Glyph_Index(f->f, i, &c) && c < 65536) f->cidmap[c] = i; } }
}
static font_t *font_of(obj *d, obj *res)
{
   int i, flags, mono = 0, serif = 0, bold = 0; font_t *f; obj *k, *de, *ff = &nothing; const char *sub, *name; size_t n = 0; d = real(d); if (d->t != O_DICT) return NULL;
   for (i = 0; i < nfonts; i++) if (fonts[i]->dict == d) return fonts[i];
   if (nfonts == FONTS_KEPT || !(f = calloc(1, sizeof(font_t)))) return NULL; f->dict = d; f->res = res; sub = get(d, "Subtype")->t == O_NAME ? get(d, "Subtype")->s : "Type1"; name = get(d, "BaseFont")->t == O_NAME ? get(d, "BaseFont")->s : "";
   if (get(d, "ToUnicode")->t == O_STREAM) cmap_read(&f->words, get(d, "ToUnicode"));
   if (!strcmp(sub, "Type3")) { obj *w = get(d, "Widths"); int first = (int)number(get(d, "FirstChar"), 0); f->three = 1; f->m = mat_of(get(d, "FontMatrix")); if (get(d, "Resources")->t == O_DICT) f->res = get(d, "Resources"); f->procs = get(d, "CharProcs"); { obj *df = get(get(d, "Encoding"), "Differences"); int c = 0; for (i = 0; i < df->n; i++) { obj *o = item(df, i); if (o->t == O_NUM) c = (int)o->v; else if (o->t == O_NAME && c >= 0 && c < 256) f->name[c++] = o->s; } } for (i = 0; i < 256; i++) f->w[i] = i >= first && i - first < w->n ? item(w, i - first)->v * f->m.a : 0; fonts[nfonts++] = f; return f; }
   k = !strcmp(sub, "Type0") ? item(get(d, "DescendantFonts"), 0) : d; de = get(k, "FontDescriptor"); flags = (int)number(get(de, "Flags"), 0);
   if ((ff = get(de, "FontFile2"))->t != O_STREAM && (ff = get(de, "FontFile3"))->t != O_STREAM) ff = get(de, "FontFile");
   if (ff->t == O_STREAM && (f->file = data_of(ff, &n, NULL, NULL)) && FT_New_Memory_Face(pg.ft, f->file, n, 0, &f->f)) { f->f = NULL; fprintf(stderr, "[media] PDF font %s cannot be read\n", name); }
   if (!f->f) { f->stand_in = 1; f->f = stand_in(name, flags, &mono, &serif, &bold); }
   if (f->f) FT_Set_Pixel_Sizes(f->f, 0, 64); if (k != d) font_wide(f, d, k, flags); else font_simple(f, d, f->f && !f->stand_in && !strcmp(FT_Get_X11_Font_Format(f->f), "TrueType") ? "TrueType" : "Type1", flags, mono, serif, bold);
   fonts[nfonts++] = f; return f;
}
/* the next letter of a string: which shape, how wide */
static int next_code(const font_t *f, const uint8_t **p, const uint8_t *e, int *gid, float *w)
{
   uint32_t c = *(*p)++, cid, u; if (!f->wide) { *gid = f->gid[c]; *w = f->w[c]; return (int)c; }
   if (f->codes.two && *p < e) c = c << 8 | *(*p)++; cid = c; if (!f->identity && !cmap_find(&f->codes, c, &cid)) cid = 0; *w = (int)cid < f->ncw && f->cw[cid] >= 0 ? f->cw[cid] : f->dw;
   if (f->stand_in) { *gid = f->f && cmap_find(&f->words, c, &u) ? (int)FT_Get_Char_Index(f->f, u) : 0; if (!*gid) *gid = -1; } else if (f->cid2gid) *gid = cid * 2 + 1 < f->ncid ? f->cid2gid[cid * 2] << 8 | f->cid2gid[cid * 2 + 1] : 0; else if (f->cidmap) *gid = (int)cid < f->ncidmap ? f->cidmap[cid] : 0; else *gid = (int)cid; return (int)c;
}
static const shape_t *shape(font_t *f, int gid, mat_t m, int sub)      /* a letter drawn once and kept; m: from its 1-unit square to pixels */
{
   uint32_t h = (uint32_t)(uintptr_t)f * 31 + gid * 2654435761u + (uint32_t)(int)(m.a * 64) * 97 + (uint32_t)(int)(m.b * 64) * 193 + (uint32_t)(int)(m.d * 64) * 389 + sub * 7919; shape_t *s; FT_Matrix t; FT_Outline *o; FT_BBox b; FT_Bitmap bm; int w, ht;
   if (!shapes && !(shapes = calloc(SHAPES, sizeof(shape_t)))) return NULL; s = &shapes[(h ^ h >> 13) & (SHAPES - 1)]; if (s->f == f && s->gid == gid && s->a == m.a && s->b == m.b && s->c == m.c && s->d == m.d && s->sub == sub) return s;
   free(s->m); memset(s, 0, sizeof(*s)); s->f = f; s->gid = gid; s->a = m.a; s->b = m.b; s->c = m.c; s->d = m.d; s->sub = sub;
   if (gid < 0 || FT_Load_Glyph(f->f, gid, FT_LOAD_NO_HINTING | FT_LOAD_NO_BITMAP) || f->f->glyph->format != FT_GLYPH_FORMAT_OUTLINE) return s;
   o = &f->f->glyph->outline; t.xx = (FT_Fixed)(m.a / 64 * 65536); t.xy = (FT_Fixed)(m.c / 64 * 65536); t.yx = (FT_Fixed)(m.b / 64 * 65536); t.yy = (FT_Fixed)(m.d / 64 * 65536); FT_Outline_Transform(o, &t); FT_Outline_Translate(o, sub * 16, 0); FT_Outline_Get_CBox(o, &b);
   b.xMin &= ~63; b.yMin &= ~63; b.xMax = (b.xMax + 63) & ~63; b.yMax = (b.yMax + 63) & ~63; w = (int)((b.xMax - b.xMin) >> 6); ht = (int)((b.yMax - b.yMin) >> 6); if (w < 1 || ht < 1 || w > 3000 || ht > 3000 || !(s->m = calloc(w, ht))) return s;
   FT_Outline_Translate(o, -b.xMin, -b.yMin); memset(&bm, 0, sizeof(bm)); bm.width = w; bm.rows = ht; bm.pitch = -w; bm.buffer = s->m; bm.num_grays = 256; bm.pixel_mode = FT_PIXEL_MODE_GRAY;      /* our rows go up the page, as the letters do */
   if (FT_Outline_Get_Bitmap(pg.ft, o, &bm)) { free(s->m); s->m = NULL; return s; } s->x = (int16_t)(b.xMin >> 6); s->y = (int16_t)(b.yMin >> 6); s->w = w; s->h = ht; return s;
}
