/* pdf_page.c : pictures inside the page, and the drawing orders that make up the page */
typedef struct { int w, h, n; uint8_t *px, *alpha; int aw, ah, stencil; } image_t;      /* n: 1 grey or 3 colours; stencil: px says where to paint */
static void image_free(image_t *i) { free(i->px); free(i->alpha); memset(i, 0, sizeof(*i)); }
static int image_load(obj *s, obj *res, image_t *im, long want, int soft)
{
   int bpc = (int)number(get(s, "BitsPerComponent"), number(get(s, "BPC"), 8)), w = (int)number(get(s, "Width"), number(get(s, "W"), 0)), h = (int)number(get(s, "Height"), number(get(s, "H"), 0)), i, x, y, n, jn = 0; obj *mask = get(s, "ImageMask"), *cso = get(s, "ColorSpace"), *dec = get(s, "Decode"), *how; const char *left; size_t len, row; uint8_t *d; cs_t *c; float lo[32], hi[32]; uint8_t lut[256][3]; int grey = 1;
   memset(im, 0, sizeof(*im)); if (mask->t == O_NULL) mask = get(s, "IM"); if (cso->t == O_NULL) cso = get(s, "CS"); if (dec->t == O_NULL) dec = get(s, "D"); im->stencil = mask->t == O_BOOL && mask->v; if (w < 1 || h < 1 || (double)w * h > 120e6) return 0; if (im->stencil) bpc = 1;
   if (!(d = data_of(s, &len, &left, &how))) return 0;
   if (left) { int adobe = 0, k = 0; uint8_t *q; if (strcmp(left, "DCTDecode") && strcmp(left, "DCT")) { static const char *told; if (told != left) fprintf(stderr, "[media] PDF picture kind %s is not supported\n", left); told = left; free(d); return 0; } q = jpeg_load(d, len, want, 0, &w, &h, &k, &adobe); free(d); if (!q || h < 1) { free(q); return 0; } d = q; jn = k; bpc = 8; len = (size_t)w * h * k; if (k == 4 && adobe) for (row = 0; row < len; row++) d[row] = 255 - d[row]; }
   im->w = w; im->h = h; c = cso->t == O_NULL ? jn == 3 ? &cs_rgb : jn == 4 ? &cs_cmyk : &cs_gray : space_of(cso, res, 0); if (jn && c->n != jn) c = jn == 3 ? &cs_rgb : jn == 4 ? &cs_cmyk : &cs_gray; n = im->stencil ? 1 : c->n; if (n < 1 || n > 32) { free(d); return 0; } row = ((size_t)w * n * bpc + 7) / 8;
   if (len < row * h) { uint8_t *q = realloc(d, row * h + 1); if (!q) { free(d); return 0; } d = q; memset(d + len, im->stencil ? 255 : 0, row * h - len); }
   if (im->stencil) { int inv = dec->t == O_ARR && item(dec, 0)->v > .5; if (!(im->px = malloc((size_t)w * h))) { free(d); return 0; } for (y = 0; y < h; y++) for (x = 0; x < w; x++) im->px[(size_t)y * w + x] = ((d[y * row + (x >> 3)] >> (7 - (x & 7)) & 1) ^ inv) ? 0 : 255; im->n = 1; free(d); return 1; }
   for (i = 0; i < n; i++) { float top = (float)((1u << (bpc > 8 ? 8 : bpc)) - 1); int adobe4 = 0; (void)adobe4; if (dec->t == O_ARR && dec->n >= n * 2) { lo[i] = item(dec, i * 2)->v; hi[i] = item(dec, i * 2 + 1)->v; } else if (c->kind == C_INDEX) { lo[i] = 0; hi[i] = top; } else if (c->kind == C_LAB) { lo[i] = i ? -100 : 0; hi[i] = 100; } else { lo[i] = 0; hi[i] = 1; } }
   if (jn == 4 && dec->t == O_ARR && item(dec, 0)->v > .5) for (i = 0; i < n; i++) { lo[i] = 0; hi[i] = 1; }      /* both ways of saying "inverted" at once */
   if (n == 1) { int top = (1 << (bpc > 8 ? 8 : bpc)) - 1; for (i = 0; i <= top; i++) { float v = lo[0] + (hi[0] - lo[0]) * i / top; to_rgb(c, &v, lut[i]); if (lut[i][0] != lut[i][1] || lut[i][1] != lut[i][2]) grey = 0; } } else grey = 0;
   im->n = grey ? 1 : 3; if (!(im->px = malloc((size_t)w * h * im->n))) { free(d); return 0; }
   for (y = 0; y < h && !pg.quit; y++)
   {
      const uint8_t *p = d + y * row; uint8_t *o = im->px + (size_t)y * w * im->n; if (c->kind == C_RGB && bpc == 8 && lo[0] == 0 && hi[0] == 1) { memcpy(o, p, w * 3); continue; }
      if (n == 1) { for (x = 0; x < w; x++) { int v = bpc == 8 ? p[x] : bpc == 16 ? p[x * 2] : p[(size_t)x * bpc >> 3] >> (8 - bpc - (x * bpc & 7)) & ((1 << bpc) - 1); if (grey) *o++ = lut[v][0]; else { *o++ = lut[v][0]; *o++ = lut[v][1]; *o++ = lut[v][2]; } } continue; }
      { uint32_t had = 0xffffffff; uint8_t rgb[3] = { 0, 0, 0 }; for (x = 0; x < w; x++) { float v[32]; uint32_t key = 0; int top = bpc >= 8 ? 255 : (1 << bpc) - 1; for (i = 0; i < n; i++) { size_t at = (size_t)x * n + i; int q = bpc == 8 ? p[at] : bpc == 16 ? p[at * 2] : p[at * bpc >> 3] >> (8 - bpc - (at * bpc & 7)) & top; v[i] = lo[i] + (hi[i] - lo[i]) * q / top; key = key * 257 + q; } if (key != had || n > 4) { to_rgb(c, v, rgb); had = key; } *o++ = rgb[0]; *o++ = rgb[1]; *o++ = rgb[2]; } }
   }
   if (!soft)
   {
      obj *m = get(s, "SMask"), *k = get(s, "Mask"); image_t a; if (m->t != O_STREAM) m = k;
      if (m->t == O_STREAM && image_load(m, res, &a, want, 1)) { if (a.n == 1) { im->alpha = a.px; im->aw = a.w; im->ah = a.h; a.px = NULL; } image_free(&a); }
      else if (k->t == O_ARR && !jn && bpc <= 8 && k->n >= n * 2 && (im->alpha = malloc((size_t)w * h))) { im->aw = w; im->ah = h; for (y = 0; y < h; y++) for (x = 0; x < w; x++) { int in = 1; for (i = 0; i < n; i++) { size_t at = (size_t)x * n + i; int q = d[y * row + (at * bpc >> 3)] >> (8 - bpc - (at * bpc & 7)) & ((1 << bpc) - 1); if (q < item(k, i * 2)->v || q > item(k, i * 2 + 1)->v) in = 0; } im->alpha[(size_t)y * w + x] = in ? 0 : 255; } }
   }
   free(d); return 1;
}
static void image_draw(const image_t *im, mat_t m, const paint_t *p)      /* the picture fills the unit square of m */
{
   mat_t r; pt_t q[4] = { place(m, 0, 0), place(m, 1, 0), place(m, 0, 1), place(m, 1, 1) }; float a = 1e9f, b = 1e9f, c = -1e9f, d = -1e9f, du, dv; int i, x, y, x0, y0, x1, y1, upright; const clip_t *k = p->clip; if (!mat_turn(m, &r)) return;
   for (i = 0; i < 4; i++) { if (q[i].x < a) a = q[i].x; if (q[i].x > c) c = q[i].x; if (q[i].y < b) b = q[i].y; if (q[i].y > d) d = q[i].y; }
   x0 = (int)floorf(a + .01f); y0 = (int)floorf(b + .01f); x1 = (int)ceilf(c - .01f); y1 = (int)ceilf(d - .01f); if (x1 <= x0) x1 = x0 + 1; if (y1 <= y0) y1 = y0 + 1; if (x0 < k->x0) x0 = k->x0; if (y0 < k->y0) y0 = k->y0; if (x1 > k->x1) x1 = k->x1; if (y1 > k->y1) y1 = k->y1; if (x1 <= x0 || y1 <= y0) return;
   if (pg.probe) { if (x0 < pg.ink[0]) pg.ink[0] = x0; if (x1 > pg.ink[2]) pg.ink[2] = x1; if (y0 < pg.ink[1]) pg.ink[1] = y0; if (y1 > pg.ink[3]) pg.ink[3] = y1; return; }
   upright = fabsf(m.b) < .01f && fabsf(m.c) < .01f; du = (fabsf(r.a) + fabsf(r.c)) * im->w; dv = (fabsf(r.b) + fabsf(r.d)) * im->h;
   for (y = y0; y < y1 && !pg.quit; y++)
   {
      uint8_t *o = pg.px + ((size_t)y * pg.w + x0) * 3; const uint8_t *mk = k->mask ? k->mask + (size_t)(y - k->y0) * (k->x1 - k->x0) - k->x0 : NULL;
      for (x = x0; x < x1; x++, o += 3)
      {
         float u = r.a * (x + .5f) + r.c * (y + .5f) + r.e, v = 1 - (r.b * (x + .5f) + r.d * (y + .5f) + r.f); int iu0, iu1, iv0, iv1, su, sv, s = 0, R = 0, G = 0, B = 0, al = 255, iu, iv;
         if (!upright && (u < 0 || u > 1 || v < 0 || v > 1)) continue; u = clampf(u, 0, .99999f); v = clampf(v, 0, .99999f); u *= im->w; v *= im->h;
         if (du > 1.2f || dv > 1.2f) { iu0 = (int)(u - du / 2 + .5f); iu1 = (int)(u + du / 2 + .5f); iv0 = (int)(v - dv / 2 + .5f); iv1 = (int)(v + dv / 2 + .5f); } else { iu0 = (int)u; iu1 = iu0 + 1; iv0 = (int)v; iv1 = iv0 + 1; }
         if (iu0 < 0) iu0 = 0; if (iv0 < 0) iv0 = 0; if (iu1 > im->w) iu1 = im->w; if (iv1 > im->h) iv1 = im->h; if (iu1 <= iu0) { iu0 = iu1 - 1; if (iu0 < 0) { iu0 = 0; iu1 = 1; } } if (iv1 <= iv0) { iv0 = iv1 - 1; if (iv0 < 0) { iv0 = 0; iv1 = 1; } } su = (iu1 - iu0 + 5) / 6; sv = (iv1 - iv0 + 5) / 6;
         for (iv = iv0; iv < iv1; iv += sv) { const uint8_t *l = im->px + (size_t)iv * im->w * im->n; for (iu = iu0; iu < iu1; iu += su, s++) { if (im->n == 1) R += l[iu]; else { R += l[iu * 3]; G += l[iu * 3 + 1]; B += l[iu * 3 + 2]; } } }
         if (im->stencil) { al = R / s; R = p->r; G = p->g; B = p->b; } else if (im->n == 1) R = G = B = R / s; else { R /= s; G /= s; B /= s; }
         if (im->alpha) { int ax = (int)(u * im->aw / im->w), ay = (int)(v * im->ah / im->h), ex = (int)((u + du) * im->aw / im->w), t = 0, z = 0, sx; if (ex <= ax) ex = ax + 1; if (ex > im->aw) ex = im->aw; if (ay >= im->ah) ay = im->ah - 1; sx = (ex - ax + 3) / 4; for (iu = ax; iu < ex; iu += sx) { t += im->alpha[(size_t)ay * im->aw + iu]; z++; } if (z) al = al * (t / z) / 255; }
         if (mk) al = al * mk[x] / 255; al = (int)(al * p->alpha); if (al >= 254) { o[0] = R; o[1] = G; o[2] = B; } else if (al > 0) { o[0] += (R - o[0]) * al / 255; o[1] += (G - o[1]) * al / 255; o[2] += (B - o[2]) * al / 255; }
      }
   }
}
/* ---- colour that changes from place to place */
static void shade_draw(obj *sh, mat_t m, const clip_t *k, float alpha, obj *res)
{
   int t = (int)number(get(sh, "ShadingType"), 0), i, x, y; mat_t r; obj *co = get(sh, "Coords"), *dm = get(sh, "Domain"), *ex = get(sh, "Extend"), *bg = get(sh, "Background"); cs_t *c = space_of(get(sh, "ColorSpace"), res, 0); uint8_t lut[256][3], back[3]; float x0, y0, r0, x1, y1, r1, d0 = dm->n >= 2 ? item(dm, 0)->v : 0, d1 = dm->n >= 2 ? item(dm, 1)->v : 1; int e0 = item(ex, 0)->v != 0, e1 = item(ex, 1)->v != 0, hasb = bg->t == O_ARR;
   if (pg.probe) return; if (hasb) { float v[32]; for (i = 0; i < bg->n && i < 32; i++) v[i] = item(bg, i)->v; to_rgb(c, v, back); } if (!mat_turn(m, &r)) return;
   if (t != 2 && t != 3 && t != 1) { hasb = 1; if (bg->t != O_ARR) memset(back, 200, 3); if (t >= 4) return; }
   if (t != 1) for (i = 0; i < 256; i++) { float v = d0 + (d1 - d0) * i / 255, o[32] = { 0 }; int n = 0; formula(get(sh, "Function"), &v, 1, o, &n); to_rgb(c, o, lut[i]); }
   x0 = item(co, 0)->v; y0 = item(co, 1)->v; if (t == 3) { r0 = item(co, 2)->v; x1 = item(co, 3)->v; y1 = item(co, 4)->v; r1 = item(co, 5)->v; } else { r0 = r1 = 0; x1 = item(co, 2)->v; y1 = item(co, 3)->v; }
   for (y = k->y0; y < k->y1 && !pg.quit; y++)
   {
      uint8_t *o = pg.px + ((size_t)y * pg.w + k->x0) * 3; const uint8_t *mk = k->mask ? k->mask + (size_t)(y - k->y0) * (k->x1 - k->x0) : NULL;
      for (x = k->x0; x < k->x1; x++, o += 3)
      {
         float ux = r.a * (x + .5f) + r.c * (y + .5f) + r.e, uy = r.b * (x + .5f) + r.d * (y + .5f) + r.f, s = -1; const uint8_t *q = NULL; int al = mk ? mk[x - k->x0] : 255, ok = 0; uint8_t one[3]; if (!al) continue;
         if (t == 1) { float v[2] = { ux, uy }, z[32] = { 0 }; int n = 0; formula(get(sh, "Function"), v, 2, z, &n); to_rgb(c, z, one); q = one; }
         else if (t == 2) { float dx = x1 - x0, dy = y1 - y0, l = dx * dx + dy * dy; s = l > 0 ? ((ux - x0) * dx + (uy - y0) * dy) / l : 0; ok = (s >= 0 || e0) && (s <= 1 || e1); }
         else { float cx = x1 - x0, cy = y1 - y0, cr = r1 - r0, px = ux - x0, py = uy - y0, a = cx * cx + cy * cy - cr * cr, b = px * cx + py * cy + r0 * cr, g = px * px + py * py - r0 * r0, z[2]; int n = 0; if (fabsf(a) < 1e-6f) { if (fabsf(b) > 1e-9f) z[n++] = g / (2 * b); } else { float w = b * b - a * g; if (w >= 0) { w = sqrtf(w); z[n++] = (b + w) / a; z[n++] = (b - w) / a; if (z[0] < z[1]) { float h = z[0]; z[0] = z[1]; z[1] = h; } } } for (i = 0; i < n && !ok; i++) if (r0 + z[i] * cr >= 0 && (z[i] >= 0 || e0) && (z[i] <= 1 || e1)) { s = z[i]; ok = 1; } }
         if (!q) { if (ok) q = lut[(int)(clampf(s, 0, 1) * 255)]; else if (hasb) q = back; else continue; } al = (int)(al * alpha); o[0] += (q[0] - o[0]) * al / 255; o[1] += (q[1] - o[1]) * al / 255; o[2] += (q[2] - o[2]) * al / 255;
      }
   }
}
/* ---- the orders */
typedef struct { cs_t *cs; uint8_t rgb[3]; obj *pattern; float alpha, comp[32]; } ink_t;
typedef struct { mat_t m; ink_t fill, line; float lw, miter, dash[12], phase; int nd, cap, join; font_t *font; float size, tc, tw, th, tl, rise; int mode; clip_t *clip; } state_t;
static void run(const uint8_t *d, size_t n, obj *res, state_t *g, mat_t base_, int deep);
static void ink_reset(ink_t *i, cs_t *c) { int k; memset(i->comp, 0, sizeof(i->comp)); if (c->kind == C_CMYK) i->comp[3] = 1; if (c->kind == C_TINT) for (k = 0; k < c->n; k++) i->comp[k] = 1; i->cs = c; i->pattern = NULL; if (c->kind != C_PATTERN) to_rgb(c, i->comp, i->rgb); }
static void run_stream(obj *s, obj *res, state_t *g, mat_t base_, int deep) { size_t n; uint8_t *d = data_of(s, &n, NULL, NULL); if (d) run(d, n, res, g, base_, deep); free(d); }
static void run_form(obj *s, obj *res, state_t *g, mat_t base_, int deep)
{
   state_t k = *g; obj *b = get(s, "BBox"), *r = get(s, "Resources"); clip_t *c; k.m = mul(mat_of(get(s, "Matrix")), g->m);
   if (b->n >= 4) { float x0 = item(b, 0)->v, y0 = item(b, 1)->v, x1 = item(b, 2)->v, y1 = item(b, 3)->v; path_clear(); path_move(place(k.m, x0, y0)); path_line(place(k.m, x1, y0)); path_line(place(k.m, x1, y1)); path_line(place(k.m, x0, y1)); path_shut(); c = clip_with_path(g->clip, 0); path_clear(); k.clip = c; } else k.clip->users++;
   if (k.clip->x1 > k.clip->x0 && k.clip->y1 > k.clip->y0) run_stream(s, r->t == O_DICT ? r : res, &k, base_, deep + 1); clip_drop(k.clip);
}
static void pattern_fill(ink_t *ink, clip_t *c, obj *res, state_t *g, mat_t base_, int deep)      /* into the clip */
{
   obj *p = ink->pattern; mat_t m = mul(mat_of(get(p, "Matrix")), base_), r; float xs, ys; if (c->x1 <= c->x0 || c->y1 <= c->y0 || deep > 6) return;
   if (get(p, "PatternType")->v == 2) { shade_draw(get(p, "Shading"), m, c, ink->alpha, res); return; } if (p->t != O_STREAM || !mat_turn(m, &r)) return;
   xs = fabsf((float)number(get(p, "XStep"), 0)); ys = fabsf((float)number(get(p, "YStep"), 0)); if (xs < .01f || ys < .01f) return;
   { float a = 1e9f, b = 1e9f, e = -1e9f, f = -1e9f; int i, j, i0, i1, j0, j1; obj *bb = get(p, "BBox"); pt_t q[4]; q[0] = place(r, c->x0, c->y0); q[1] = place(r, c->x1, c->y0); q[2] = place(r, c->x0, c->y1); q[3] = place(r, c->x1, c->y1); for (i = 0; i < 4; i++) { if (q[i].x < a) a = q[i].x; if (q[i].x > e) e = q[i].x; if (q[i].y < b) b = q[i].y; if (q[i].y > f) f = q[i].y; }
     i0 = (int)floorf((a - item(bb, 2)->v) / xs); i1 = (int)ceilf((e - item(bb, 0)->v) / xs); j0 = (int)floorf((b - item(bb, 3)->v) / ys); j1 = (int)ceilf((f - item(bb, 1)->v) / ys); if ((double)(i1 - i0 + 1) * (j1 - j0 + 1) > 1500) return;
     { size_t n; uint8_t *d = data_of(p, &n, NULL, NULL); for (j = j0; j <= j1 && !pg.quit; j++) for (i = i0; i <= i1; i++) { state_t k = *g; mat_t t = { 1, 0, 0, 1, i * xs, j * ys }; k.m = mul(t, m); k.clip = c; if (get(p, "PaintType")->v == 2) { k.fill = *ink; k.fill.pattern = NULL; k.line = k.fill; if (ink->cs->base) to_rgb(ink->cs->base, ink->comp, k.fill.rgb); memcpy(k.line.rgb, k.fill.rgb, 3); } else { ink_reset(&k.fill, &cs_gray); ink_reset(&k.line, &cs_gray); } if (d) run(d, n, get(p, "Resources"), &k, base_, deep + 1); } free(d); } }
}
static void path_paint(state_t *g, int fill_, int line, int even, obj *res, mat_t base_, int deep)
{
   paint_t p; if (!path_.n) return;
   if (fill_) { if (g->fill.pattern) { clip_t *c = clip_with_path(g->clip, even); int n = path_.n, s = path_.nsub; pt_t *q = malloc(n * sizeof(pt_t)); int *b = malloc(s * sizeof(int)); if (q && b) { memcpy(q, path_.p, n * sizeof(pt_t)); memcpy(b, path_.sub, s * sizeof(int)); pattern_fill(&g->fill, c, res, g, base_, deep); memcpy(path_.p, q, n * sizeof(pt_t)); memcpy(path_.sub, b, s * sizeof(int)); path_.n = n; path_.nsub = s; } free(q); free(b); clip_drop(c); } else { p.r = g->fill.rgb[0]; p.g = g->fill.rgb[1]; p.b = g->fill.rgb[2]; p.alpha = g->fill.alpha; p.clip = g->clip; path_edges(); sweep(even, g->clip, put_row, &p); } }
   if (line)
   {
      float k = sqrtf(fabsf(g->m.a * g->m.d - g->m.b * g->m.c)), r = g->lw * k / 2, ds[12]; int i; p.r = g->line.rgb[0]; p.g = g->line.rgb[1]; p.b = g->line.rgb[2]; p.alpha = g->line.alpha; p.clip = g->clip; if (r < .5f) { p.alpha *= clampf(r * 2, .45f, 1); r = .5f; }
      for (i = 0; i < g->nd; i++) ds[i] = g->dash[i] * k; stroke_edges(r, g->cap, g->join, g->miter, ds, g->nd, g->phase * k); sweep(0, g->clip, put_row, &p);
   }
}
static void show(state_t *g, mat_t *tm, const obj *s, obj *res, mat_t base_, int deep)
{
   const uint8_t *p = (uint8_t *)s->s, *e = p + s->n; font_t *f = g->font; paint_t ink; if (!f || s->t != O_STR) return; ink.r = g->fill.rgb[0]; ink.g = g->fill.rgb[1]; ink.b = g->fill.rgb[2]; ink.alpha = g->fill.alpha; ink.clip = g->clip; if ((g->mode & 3) == 1) { ink.r = g->line.rgb[0]; ink.g = g->line.rgb[1]; ink.b = g->line.rgb[2]; ink.alpha = g->line.alpha; }
   while (p < e && !pg.quit)
   {
      int gid = 0, c; float w = 0; mat_t t = { g->size * g->th, 0, 0, g->size, 0, g->rise }, m; c = next_code(f, &p, e, &gid, &w);
      m = mul(mul(t, *tm), g->m);
      if ((g->mode & 3) != 3 && g->mode < 7)
      {
         if (f->three) { obj *cp = f->name[c & 255] ? get(f->procs, f->name[c & 255]) : &nothing; if (cp->t == O_STREAM && deep < 6) { state_t k = *g; k.m = mul(f->m, m); k.clip->users++; run_stream(cp, f->res, &k, base_, deep + 1); clip_drop(k.clip); } }
         else if (f->f && gid >= 0 && m.e > -4000 && m.e < 8000)
         {
            float px = floorf(m.e), mx = 1; int sub = (int)((m.e - px) * 4); const shape_t *sh; mat_t k = m; if (f->stand_in && w > 0) { if (!FT_Load_Glyph(f->f, gid, FT_LOAD_NO_HINTING | FT_LOAD_NO_BITMAP)) { float own = f->f->glyph->linearHoriAdvance / 65536.f / 64; if (own > 0) mx = clampf(w / own, .55f, 1.15f); } k.a *= mx; k.b *= mx; }
            sh = shape(f, gid, k, sub); if (sh && sh->m) { int x0 = (int)px + sh->x, y0 = (int)floorf(m.f + .5f) + sh->y, i, a = x0 < g->clip->x0 ? g->clip->x0 : x0, b = x0 + sh->w > g->clip->x1 ? g->clip->x1 : x0 + sh->w; if (a < b) for (i = 0; i < sh->h; i++) if (y0 + i >= g->clip->y0 && y0 + i < g->clip->y1) put_row(y0 + i, a, b, sh->m + i * sh->w + a - x0, &ink); }
         }
      }
      { float dx = (w * g->size + g->tc + (c == 32 && (!f->wide || !f->codes.two) ? g->tw : 0)) * g->th; mat_t mv_ = { 1, 0, 0, 1, dx, 0 }; *tm = mul(mv_, *tm); }
   }
}
static void run(const uint8_t *d, size_t n, obj *res, state_t *g, mat_t base_, int deep)
{
   arena_t *m = NULL; lex_t l = { d, d + n, &m, 0 }; obj *o, *q[64]; state_t *stack[64]; int k = 0, sp = 0, clip_next = 0, i; mat_t tm = { 1, 0, 0, 1, 0, 0 }, lm = tm; pt_t cur = { 0, 0 }; clip_t *first = g->clip; if (deep > 12) return;
   g->clip->users++;
#define N(i) (k > (i) && q[i]->t == O_NUM ? (float)q[i]->v : 0)
#define IS(s) (!strcmp(p, s))
   while (!pg.quit && (o = lex_obj(&l, 0)))
   {
      const char *p; if (o->t != O_OP) { if (k == 64) { memmove(q, q + 1, 63 * sizeof(*q)); k = 63; } q[k++] = o; continue; } p = o->s;
      if (IS("q")) { if (sp < 64 && (stack[sp] = malloc(sizeof(state_t)))) { *stack[sp++] = *g; g->clip->users++; } } else if (IS("Q")) { if (sp) { clip_drop(g->clip); *g = *stack[--sp]; free(stack[sp]); } }
      else if (IS("cm")) { mat_t t = { N(0), N(1), N(2), N(3), N(4), N(5) }; g->m = mul(t, g->m); }
      else if (IS("m")) { cur.x = N(0); cur.y = N(1); path_move(place(g->m, cur.x, cur.y)); } else if (IS("l")) { cur.x = N(0); cur.y = N(1); path_line(place(g->m, cur.x, cur.y)); }
      else if (IS("c")) { path_curve(place(g->m, N(0), N(1)), place(g->m, N(2), N(3)), place(g->m, N(4), N(5))); cur.x = N(4); cur.y = N(5); } else if (IS("v")) { path_curve(path_.at, place(g->m, N(0), N(1)), place(g->m, N(2), N(3))); } else if (IS("y")) path_curve(place(g->m, N(0), N(1)), place(g->m, N(2), N(3)), place(g->m, N(2), N(3)));
      else if (IS("h")) path_shut(); else if (IS("re")) { float x = N(0), y = N(1), w = N(2), h = N(3); path_move(place(g->m, x, y)); path_line(place(g->m, x + w, y)); path_line(place(g->m, x + w, y + h)); path_line(place(g->m, x, y + h)); path_shut(); }
      else if (IS("W")) { clip_next = 1; k = 0; continue; } else if (IS("W*")) { clip_next = 2; k = 0; continue; }
      else if (IS("f") || IS("F") || IS("f*") || IS("B") || IS("B*") || IS("b") || IS("b*") || IS("S") || IS("s") || IS("n"))
      {
         if (*p == 'b' || *p == 's') path_shut(); if (*p != 'n') path_paint(g, (*p | 32) == 'f' || (*p | 32) == 'b', (*p | 32) == 's' || (*p | 32) == 'b', p[1] == '*', res, base_, deep); if (clip_next) { clip_t *c = clip_with_path(g->clip, clip_next == 2); clip_drop(g->clip); g->clip = c; clip_next = 0; } path_clear();
      }
      else if (IS("w")) g->lw = N(0); else if (IS("J")) g->cap = (int)N(0); else if (IS("j")) g->join = (int)N(0); else if (IS("M")) g->miter = N(0);
      else if (IS("d")) { g->nd = 0; if (k > 1 && q[0]->t == O_ARR) for (i = 0; i < q[0]->n && i < 12; i++) g->dash[g->nd++] = (float)q[0]->a[i]->v; g->phase = N(1); }
      else if (IS("gs") && k && q[0]->t == O_NAME) { obj *e = get(get(res, "ExtGState"), q[0]->s), *t; if ((t = get(e, "ca"))->t == O_NUM) g->fill.alpha = t->v; if ((t = get(e, "CA"))->t == O_NUM) g->line.alpha = t->v; if ((t = get(e, "LW"))->t == O_NUM) g->lw = t->v; if ((t = get(e, "Font"))->t == O_ARR) { g->font = font_of(item(t, 0), res); g->size = item(t, 1)->v; } }
      else if (IS("g") || IS("rg") || IS("k") || IS("G") || IS("RG") || IS("K")) { ink_t *c = isupper((uint8_t)*p) ? &g->line : &g->fill; cs_t *s = (*p | 32) == 'g' ? &cs_gray : (*p | 32) == 'r' ? &cs_rgb : &cs_cmyk; c->cs = s; c->pattern = NULL; for (i = 0; i < s->n; i++) c->comp[i] = N(i); to_rgb(s, c->comp, c->rgb); }
      else if ((IS("cs") || IS("CS")) && k) ink_reset(*p == 'C' ? &g->line : &g->fill, space_of(q[0], res, 0));
      else if (IS("sc") || IS("scn") || IS("SC") || IS("SCN")) { ink_t *c = *p == 'S' ? &g->line : &g->fill; if (!c->cs) c->cs = &cs_gray; for (i = 0; i < k && i < 32; i++) c->comp[i] = N(i); if (k && q[k - 1]->t == O_NAME) { c->pattern = get(get(res, "Pattern"), q[k - 1]->s); if (c->pattern->t == O_NULL) c->pattern = NULL; c->rgb[0] = c->rgb[1] = c->rgb[2] = 128; } else { c->pattern = NULL; if (c->cs->kind != C_PATTERN) to_rgb(c->cs, c->comp, c->rgb); } }
      else if (IS("BT")) { tm = lm = (mat_t){ 1, 0, 0, 1, 0, 0 }; } else if (IS("Tc")) g->tc = N(0); else if (IS("Tw")) g->tw = N(0); else if (IS("Tz")) g->th = N(0) / 100; else if (IS("TL")) g->tl = N(0); else if (IS("Ts")) g->rise = N(0); else if (IS("Tr")) g->mode = (int)N(0);
      else if (IS("Tf") && k > 1 && q[0]->t == O_NAME) { g->font = font_of(get(get(res, "Font"), q[0]->s), res); g->size = N(1); }
      else if (IS("Td") || IS("TD")) { mat_t t = { 1, 0, 0, 1, N(0), N(1) }; if (p[1] == 'D') g->tl = -N(1); tm = lm = mul(t, lm); } else if (IS("Tm")) { mat_t t = { N(0), N(1), N(2), N(3), N(4), N(5) }; tm = lm = t; } else if (IS("T*")) { mat_t t = { 1, 0, 0, 1, 0, -g->tl }; tm = lm = mul(t, lm); }
      else if (IS("Tj")) { if (k) show(g, &tm, q[k - 1], res, base_, deep); } else if (IS("'") || IS("\"")) { mat_t t = { 1, 0, 0, 1, 0, -g->tl }; if (*p == '"') { g->tw = N(0); g->tc = N(1); } tm = lm = mul(t, lm); if (k) show(g, &tm, q[k - 1], res, base_, deep); }
      else if (IS("TJ")) { if (k && q[0]->t == O_ARR) for (i = 0; i < q[0]->n; i++) { obj *e = q[0]->a[i]; if (e->t == O_NUM) { mat_t t = { 1, 0, 0, 1, -(float)e->v / 1000 * g->size * g->th, 0 }; tm = mul(t, tm); } else show(g, &tm, e, res, base_, deep); } }
      else if (IS("Do") && k && q[0]->t == O_NAME)
      {
         obj *x = get(get(res, "XObject"), q[0]->s); if (named(get(x, "Subtype"), "Form")) run_form(x, res, g, base_, deep);
         else if (x->t == O_STREAM) { image_t im; paint_t c = { g->fill.rgb[0], g->fill.rgb[1], g->fill.rgb[2], g->fill.alpha, g->clip }; long want = (long)(fabsf(g->m.a * g->m.d - g->m.b * g->m.c) * 1.2f) + 64; if (pg.probe) { memset(&im, 0, sizeof(im)); im.w = im.h = 1; image_draw(&im, g->m, &c); } else if (image_load(x, res, &im, want, 0)) { image_draw(&im, g->m, &c); image_free(&im); } else { path_clear(); path_move(place(g->m, 0, 0)); path_line(place(g->m, 1, 0)); path_line(place(g->m, 1, 1)); path_line(place(g->m, 0, 1)); path_shut(); c.r = c.g = c.b = 215; path_edges(); sweep(0, g->clip, put_row, &c); path_clear(); } }
      }
      else if (IS("sh") && k && q[0]->t == O_NAME) shade_draw(get(get(res, "Shading"), q[0]->s), g->m, g->clip, g->fill.alpha, res);
      else if (IS("BI"))
      {
         obj *s = take(&m, sizeof(obj)), *v; int c = 0; const uint8_t *a, *e; s->a = take(&m, 80 * sizeof(obj *)); s->t = O_STREAM; while ((v = lex_obj(&l, 0)) && !(v->t == O_OP && !strcmp(v->s, "ID"))) if (c < 80) s->a[c++] = v; s->n = c / 2; if (!v) break; l.p++; a = l.p;
         for (e = a; e + 2 < l.e; e++) if (e[0] == 'E' && e[1] == 'I' && (e == a || is_space(e[-1])) && (e + 2 == l.e || is_space(e[2]))) { const uint8_t *z = e + 2; int fine = 1; for (; z < l.e && z < e + 12; z++) if (*z > 127 || (*z < 32 && !is_space(*z))) fine = 0; if (fine) break; }
         if (!pg.probe)      /* a small picture written inside the orders: read it as if it were the whole file */
         {
            view_t keep = pdf.v, in = { a, (size_t)(e - a) }; int lock = pdf.crypt, ok; image_t im; paint_t ink = { g->fill.rgb[0], g->fill.rgb[1], g->fill.rgb[2], g->fill.alpha, g->clip };
            for (i = 0; i < s->n; i++) if (!strcmp(s->a[i * 2]->s, "L") || !strcmp(s->a[i * 2]->s, "Length")) s->a[i * 2]->s = (char *)"-";
            pdf.v = in; pdf.crypt = 0; ok = image_load(s, res, &im, 1L << 30, 1); pdf.v = keep; pdf.crypt = lock; if (ok) { image_draw(&im, g->m, &ink); image_free(&im); }
         }
         l.p = e + 2;
      }
      k = 0; arena_reset(&m);
   }
#undef N
#undef IS
   while (sp) { clip_drop(g->clip); *g = *stack[--sp]; free(stack[sp]); } clip_drop(g->clip); g->clip = first; arena_free(&m);
}
/* ---- one page. box: the page's own area in points; turned as the file asks */
static void page_box(int i, float b[4], int *turn)
{
   obj *p = pdf.pages[i], *m = get(p, "CropBox"); int k; if (m->n < 4) m = get(p, "MediaBox"); if (m->n < 4) { b[0] = b[1] = 0; b[2] = 612; b[3] = 792; } else for (k = 0; k < 4; k++) b[k] = item(m, k)->v; if (b[0] > b[2]) { float t = b[0]; b[0] = b[2]; b[2] = t; } if (b[1] > b[3]) { float t = b[1]; b[1] = b[3]; b[3] = t; } if (b[2] - b[0] < 5 || b[3] - b[1] < 5) { b[0] = b[1] = 0; b[2] = 612; b[3] = 792; } *turn = ((((int)number(get(p, "Rotate"), 0) / 90) % 4) + 4) % 4;
}
static void page_size(int i, float *w, float *h) { float b[4]; int t; page_box(i, b, &t); *w = t & 1 ? b[3] - b[1] : b[2] - b[0]; *h = t & 1 ? b[2] - b[0] : b[3] - b[1]; }
static int page_draw(int i, float scale, float ox, float oy, int w, int h, uint8_t *px)      /* px: w x h x 3; the page's top left corner is at (-ox, -oy). NULL: only measure into pg.ink */
{
   float b[4]; int t, k; state_t g; obj *p = pdf.pages[i], *c = get(p, "Contents"); mat_t m; out_t all = { NULL, 0, 0 }; page_box(i, b, &t);
   if (t == 0) m = (mat_t){ scale, 0, 0, -scale, -b[0] * scale, b[3] * scale }; else if (t == 1) m = (mat_t){ 0, scale, scale, 0, -b[1] * scale, -b[0] * scale }; else if (t == 2) m = (mat_t){ -scale, 0, 0, scale, b[2] * scale, -b[1] * scale }; else m = (mat_t){ 0, -scale, -scale, 0, b[3] * scale, b[2] * scale }; m.e -= ox; m.f -= oy;
   pg.px = px; pg.w = w; pg.h = h; pg.probe = !px; pg.ink[0] = w; pg.ink[1] = h; pg.ink[2] = pg.ink[3] = 0; if (px) memset(px, 255, (size_t)w * h * 3); path_clear(); if (nfonts > 40) fonts_clear();
   for (k = 0; k < (c->t == O_ARR ? c->n : 1); k++) { size_t n; uint8_t *d = data_of(c->t == O_ARR ? item(c, k) : c, &n, NULL, NULL); if (d && out_room(&all, n + 2)) { memcpy(all.b + all.n, d, n); all.n += n; all.b[all.n++] = '\n'; } free(d); }
   memset(&g, 0, sizeof(g)); g.m = m; g.lw = 1; g.miter = 10; g.th = 1; g.fill.alpha = g.line.alpha = 1; ink_reset(&g.fill, &cs_gray); ink_reset(&g.line, &cs_gray); g.clip = clip_new(0, 0, w, h); if (all.b) run(all.b, all.n, get(p, "Resources"), &g, m, 0); clip_drop(g.clip); free(all.b); arena_reset(&pg.m); fn_table = fn_text = NULL; return !pg.quit;
}
