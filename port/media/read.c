/* read.c : the reader: turning pages, letter size, paper, contents, and holding the console upright. Books are laid out by book.c, PDF pages drawn by a second thread */
static const struct { const char *name; uint8_t paper[3], ink[3]; } papers[] = { { "White", { 248, 248, 240 }, { 24, 24, 26 } }, { "Sepia", { 240, 226, 200 }, { 62, 44, 30 } }, { "Dark", { 18, 19, 23 }, { 196, 198, 204 } } };
static int paper; static uint16_t P_, I_, D_;      /* paper, ink, dim ink */
static void paper_set(void) { const uint8_t *p = papers[paper].paper, *i = papers[paper].ink; P_ = rgb565(p[0], p[1], p[2]); I_ = rgb565(i[0], i[1], i[2]); D_ = rgb565((p[0] + i[0]) / 2, (p[1] + i[1]) / 2, (p[2] + i[2]) / 2); }
static void reader_load(void) { FILE *h = fopen(MINE "reader.txt", "r"); int a, b, c; if (h) { if (fscanf(h, "%d %d %d", &a, &b, &c) == 3) { if (a >= 14 && a <= 40) text_size = a; paper = b % 3; page_up = c & 1; } fclose(h); } if (paper < 0) paper = 0; paper_set(); }
static void reader_save(void) { char b[40]; snprintf(b, sizeof(b), "%d %d %d\n", text_size, paper, page_up); save_file("reader.txt", b); }
static char notice[160]; static uint32_t notice_at; static void notify(const char *f, ...) { va_list a; va_start(a, f); vsnprintf(notice, sizeof(notice), f, a); va_end(a); notice_at = now_ms(); }
static int notice_on(void) { return *notice && now_ms() - notice_at < 1600; }
static void notice_put(void) { int w = page_width(SANS, 17, notice) + 36, x = (PW() - w) / 2, y = PH() - 92; if (!notice_on()) return; page_fill(x, y, w, 40, I_); page_text(SANS, 17, lang_turn(notice), x + 18, y + 26, P_, 0); }
static void footer(const char *left, const char *right)
{
   char b[60]; time_t s = time(NULL); struct tm m; int x, y = PH() - 11, rw; gmtime_r(&s, &m); if (clock_known()) snprintf(b, sizeof(b), "%s     %d:%02d", right, m.tm_hour, m.tm_min); else snprintf(b, sizeof(b), "%s", right); if (osd.bat >= 0) { size_t l = strlen(b); snprintf(b + l, sizeof(b) - l, "     %d%%", osd.bat); }
   rw = page_width(SANS, 13, b); x = PW() - 20 - rw; page_text(SANS, 13, b, x, y, D_, 0); page_text(SANS, 13, left, 20, y, D_, x - 50);
}
static const char *keys_part(const char *line, int right)      /* "Next page   A, Right, Down": what it does, or the buttons for it */
{
   static char b[160]; const char *s = T(line), *cut = strstr(s, "   "); if (!cut) return right ? "" : s;
   if (right) return cut + strspn(cut, " "); snprintf(b, sizeof(b), "%.*s", (int)(cut - s), s); return b;
}
static void keys_help(const char *const *l, int n)      /* two columns; smaller letters if they would not fit (a book held upright) */
{
   int i, k, side, size = 17, col[2], w, h = n * 27 + 40, x, y;
   do { size--; col[0] = col[1] = 0; for (i = 0; i < n; i++) for (side = 0; side < 2; side++) if ((k = page_width(SANS, size, keys_part(l[i], side))) > col[side]) col[side] = k; w = col[0] + 32 + col[1] + 48; } while (w > PW() - 16 && size > 11);
   x = (PW() - w) / 2; y = (PH() - h) / 2; page_fill(x, y, w, h, I_);
   for (i = 0; i < n; i++) for (side = 0; side < 2; side++) page_text(SANS, size, lang_turn(keys_part(l[i], side)), x + 24 + side * (col[0] + 32), y + 40 + i * 27, P_, 0);
}
/* a list to choose from; returns the choice or -1 */
static int choose(const char *title, char **names, int n, int sel)
{
   int top = -1, rows, dirty = 1, i; key_held = 0xffff;
   while (!stop)
   {
      uint32_t k = upkeep(keys(UP | DOWN | LEFT | RIGHT | L1 | R1), 1); rows = (PH() - 80) / 32; if (k & (UP | LEFT)) sel--; if (k & (DOWN | RIGHT)) sel++; if (k & L1) sel -= rows; if (k & R1) sel += rows; sel = sel < 0 ? 0 : sel >= n ? n - 1 : sel; if (k & BTN_A) return sel; if (k & (BTN_B | SELECT)) return -1; if (!k && !dirty) { usleep(20000); continue; } dirty = 0;
      top = sel - rows / 2; if (top > n - rows) top = n - rows; if (top < 0) top = 0; page_fill(0, 0, PW(), PH(), P_); page_text(SANS_BOLD, 20, lang_turn(T(title)), 40, 42, I_, PW() - 80);
      for (i = top; i < n && i < top + rows; i++) { int y = 60 + (i - top) * 32; if (i == sel) page_fill(28, y, PW() - 56, 32, I_); page_text(SANS, 17, names[i], 44, y + 22, i == sel ? P_ : I_, PW() - 100); } screen_show();
   }
   return -1;
}
static int reader_keys(uint32_t *k)      /* what all books share. 1: lay out again */
{
   int again = 0; if (*k & BTN_Y) { paper = (paper + 1) % 3; paper_set(); notify(T("Paper: %s"), T(papers[paper].name)); reader_save(); } if (*k & START) { page_up = !page_up; notify("%s", T(page_up ? "Hold the console upright, D-pad below" : "Hold the console as usual")); reader_save(); again = 1; } return again;
}
static int read_text(const char *path)
{
   static const char *const how[] = { "Next page   A, Right, Down", "Previous page   Left, Up", "Chapter   L1 / R1", "Letter size   X", "Paper colour   Y", "Upright or on its side   Start", "Contents   Select", "Close   B" }; char side_[40], b[40]; int page, at, dirty = 1, i, seen = 0; double from; uint32_t t0; int nhead = 0, *head;
   if (!book_open(path)) return 3; from = place_get(path, side_, sizeof(side_)); t0 = now_ms(); lay_out(); page = from > 0 ? page_of((int)from) : 0; head = malloc((bk.nb + 1) * sizeof(int)); if (!head) return 1; for (i = 0; i < bk.nb; i++) if (bk.b[i].kind == B_HEAD) head[nhead++] = i;
   fprintf(stderr, "[media] book: %d letters, %d blocks, %d pages, laid out in %u ms, %d chapters\n", bk.n, bk.nb, bk.np, now_ms() - t0, nhead); if (from < 0) seen = -1; at = bk.page[page] < bk.nr ? bk.r[bk.page[page]].at : 0; notice_at = 0; *notice = 0;
   while (!stop)
   {
      uint32_t k = upkeep(keys(LEFT | RIGHT | UP | DOWN), 1); int was = page, ch = -1, had_note = notice_on(); if (seen < 0 && k) { seen = 1; k &= BTN_B; dirty = 1; }
      if (k & BTN_B) break; if (reader_keys(&k)) { lay_out(); page = page_of(at); dirty = 1; } if (k & BTN_Y) dirty = 1;
      if (k & BTN_X) { text_size = text_size >= 34 ? 16 : text_size + 3; notify(T("Letter size %d"), text_size); reader_save(); lay_out(); page = page_of(at); was = page; dirty = 1; }
      if (k & (BTN_A | RIGHT | DOWN) && page + 1 < bk.np) page++; if (k & (LEFT | UP) && page > 0) page--;
      for (i = 0; i < nhead && bk.b[head[i]].at <= bk.r[(page + 1 < bk.np ? bk.page[page + 1] : bk.nr) - 1].at; i++) ch = i;
      if (k & R1) { for (i = 0; i < nhead; i++) { int p = page_of(bk.b[head[i]].at); if (p > page) { page = p; break; } } if (i == nhead) page = bk.np - 1; } if (k & L1) { int to = 0; for (i = 0; i < nhead; i++) { int p = page_of(bk.b[head[i]].at); if (p < page) to = p; } page = to; }
      if (k & SELECT && nhead) { char **n = calloc(nhead, sizeof(char *)); int c; for (i = 0; n && i < nhead; i++) { const block_t *q = &bk.b[head[i]]; char *z = n[i] = malloc(q->len + 1); int j; for (j = 0; z && j < q->len; j++) if ((uint8_t)bk.t[q->at + j] >= 6) *z++ = bk.t[q->at + j]; else if (bk.t[q->at + j] == NEWLINE) *z++ = ' '; if (z) *z = 0; } if (n) { c = choose("Contents", n, nhead, ch < 0 ? 0 : ch); if (c >= 0) page = page_of(bk.b[head[c]].at); for (i = 0; i < nhead; i++) free(n[i]); free(n); } key_held = 0xffff; dirty = 1; }
      if (page != was) { at = bk.r[bk.page[page]].at; dirty = 1; } if (!dirty && had_note == notice_on()) { if (*notice && !notice_on()) { *notice = 0; dirty = 1; } usleep(15000); if (!dirty) continue; }
      page_put(page, I_, P_); { char t[160]; const block_t *q = ch >= 0 ? &bk.b[head[ch]] : NULL; int j, z = 0; if (q) { for (j = 0; j < q->len && z < 150; j++) if ((uint8_t)bk.t[q->at + j] >= 32) t[z++] = bk.t[q->at + j]; t[z] = 0; } snprintf(b, sizeof(b), "%d / %d", page + 1, bk.np); footer(q ? t : bk.name, b); } if (seen < 0) keys_help(how, 8); notice_put(); screen_show(); dirty = 0;
   }
   place_set(path, page + 1 >= bk.np && bk.np > 3 ? -1 : at, NULL); zip_close(&bk.zip); return 0;
}

/* ---- PDF: a second thread draws pages, the next one ahead of time */
typedef struct { int page, w, h; float scale, ox, oy; uint8_t *px; uint32_t used; } sheet_t;
static struct { pthread_t t; pthread_mutex_t lock; sheet_t s[3]; volatile int want, ahead, quit, busy, view; int slow; } pv = { .lock = PTHREAD_MUTEX_INITIALIZER, .want = -1, .ahead = -1 };
static const char *const views[] = { "Width of the text", "Whole page", "Larger", "Largest" };
static uint8_t *cut; static float (*cuts)[4];      /* what each page needs, without its empty edges; in points */
static void page_cut(int i, float *w, float *h)
{
   float *c = cuts[i], k = .5f; if (!cut[i]) { page_size(i, w, h); if (page_draw(i, k, 0, 0, (int)(*w * k) + 1, (int)(*h * k) + 1, NULL)) { cut[i] = 1; if (pg.ink[2] > pg.ink[0]) { c[0] = clampf(pg.ink[0] / k - 8, 0, *w); c[1] = clampf(pg.ink[1] / k - 8, 0, *h); c[2] = clampf(pg.ink[2] / k + 8, 0, *w); c[3] = clampf(pg.ink[3] / k + 8, 0, *h); } else { c[0] = c[1] = 0; c[2] = *w; c[3] = *h; } if (c[2] - c[0] < *w * .4f) { float m = *w * .2f; if (c[0] > m) c[0] = m; if (c[2] < *w - m) c[2] = *w - m; } } } page_size(i, w, h);
}
static sheet_t *sheet_find(int page, int view, int up) { int i; for (i = 0; i < 3; i++) if (pv.s[i].px && pv.s[i].page == (page << 4 | view << 1 | up)) return &pv.s[i]; return NULL; }
static void *pdf_thread(void *x)
{
   (void)x; while (!pv.quit)
   {
      int job, v = pv.view, up = page_up, i, best = 0, ahead = 0; float w, h, k, x0 = 0, y0 = 0, cw, chh; sheet_t n; uint32_t t; pthread_mutex_lock(&pv.lock); job = pv.want; if (job < 0 || sheet_find(job, v, up)) { ahead = 1; job = pv.ahead; if (job < 0 || sheet_find(job, v, up)) job = -1; } pv.busy = job >= 0 && !ahead; pthread_mutex_unlock(&pv.lock); if (job < 0) { usleep(10000); continue; }
      t = now_ms(); pg.quit = 0; memset(&n, 0, sizeof(n)); n.page = job << 4 | v << 1 | up; if (v == 1) { page_size(job, &w, &h); k = (float)PW() / w; if (h * k > PH()) k = PH() / h; cw = w; chh = h; } else { page_cut(job, &w, &h); if (!cut[job]) continue; x0 = cuts[job][0]; y0 = cuts[job][1]; cw = cuts[job][2] - x0; chh = cuts[job][3] - y0; k = PW() / cw * (v == 2 ? 1.5f : v == 3 ? 2.2f : 1); if (k > 6) k = 6; }
      n.w = (int)(cw * k + .5f); n.h = (int)(chh * k + .5f); if (n.w < 1) n.w = 1; if (n.h < 1) n.h = 1; if ((double)n.w * n.h * 3 > 30e6) { float z = sqrtf(30e6f / 3 / ((float)n.w * n.h)); k *= z; n.w = (int)(n.w * z); n.h = (int)(n.h * z); } n.scale = k;
      if (!(n.px = malloc((size_t)n.w * n.h * 3))) { pthread_mutex_lock(&pv.lock); for (i = 0; i < 3; i++) if (pv.s[i].px && pv.s[i].page >> 4 != pv.want) { free(pv.s[i].px); pv.s[i].px = NULL; } pthread_mutex_unlock(&pv.lock); usleep(50000); continue; }
      if (!page_draw(job, k, x0 * k, y0 * k, n.w, n.h, n.px)) { free(n.px); continue; }      /* called off: another page is wanted */
      t = now_ms() - t; if ((int)t > pv.slow) { pv.slow = t; fprintf(stderr, "[media] page %d drawn in %u ms, %d x %d\n", job + 1, t, n.w, n.h); }
      pthread_mutex_lock(&pv.lock); { static uint32_t clock_; n.used = ++clock_; } for (i = 0; i < 3; i++) if (!pv.s[i].px) { best = i; break; } else if (pv.s[i].page >> 4 != pv.want && (pv.s[best].page >> 4 == pv.want || pv.s[i].used < pv.s[best].used)) best = i; free(pv.s[best].px); pv.s[best] = n; pv.busy = 0; pthread_mutex_unlock(&pv.lock);
   }
   return NULL;
}
static void sheet_put(const sheet_t *s, float x, float y)
{
   int pw = PW(), ph = PH(), dx = s->w < pw ? (pw - s->w) / 2 : 0, dy = s->h < ph ? (ph - s->h) / 2 : 0, sx = (int)x, sy = (int)y, i, j, w = s->w - sx < pw ? s->w - sx : pw, h = s->h - sy < ph ? s->h - sy : ph; const uint8_t *p = papers[paper].paper, *q = papers[paper].ink; static uint8_t lut[3][256]; for (i = 0; i < 3; i++) for (j = 0; j < 256; j++) lut[i][j] = paper == 0 ? j : q[i] + (p[i] - q[i]) * j / 255; page_fill(0, 0, pw, ph, paper ? P_ : rgb565(255, 255, 255));
   if (page_up) for (j = 0; j < h; j++) { const uint8_t *a = s->px + ((size_t)(sy + j) * s->w + sx) * 3; uint16_t *d = spot_at(dx, dy + j); for (i = 0; i < w; i++, a += 3) d[-i] = dither(lut[0][a[0]], lut[1][a[1]], lut[2][a[2]], i, j); }
   else { int bj; for (bj = 0; bj < h; bj += 32) for (i = 0; i < w; i++) { const uint8_t *a = s->px + ((size_t)(sy + bj) * s->w + sx + i) * 3; uint16_t *d = spot_at(dx + i, dy + bj); int e = h - bj < 32 ? h - bj : 32; for (j = 0; j < e; j++, a += s->w * 3) d[-j] = dither(lut[0][a[0]], lut[1][a[1]], lut[2][a[2]], i, bj + j); } }
}
typedef struct { char **n; int *p; int c, room; } toc_t;
static int page_index(obj *d)      /* a place in the file: the page's number */
{
   int i, num; d = real(d); if (d->t == O_DICT) d = get(d, "D"); if (d->t == O_NAME || d->t == O_STR)
   {
      obj *t = &nothing; const char *s = d->s; int l = d->n; if (d->t == O_NAME) t = get(get(pdf.root, "Dests"), s);
      if (t->t == O_NULL) { obj *k = get(get(pdf.root, "Names"), "Dests"); int deep = 0; while (deep++ < 20 && k->t == O_DICT) { obj *n = get(k, "Names"), *ks = get(k, "Kids"); if (n->t == O_ARR) { for (i = 0; i + 1 < n->n; i += 2) { obj *q = item(n, i); if (q->n == l && !memcmp(q->s, s, l)) { t = item(n, i + 1); break; } } break; } for (i = 0, k = &nothing; i < ks->n; i++) { obj *m = get(item(ks, i), "Limits"), *b = item(m, 1); if (b->t == O_STR) { int z = b->n < l ? b->n : l, c = memcmp(s, b->s, z); if (c < 0 || (!c && l <= b->n)) { k = item(ks, i); break; } } } } }
      d = t->t == O_DICT ? get(t, "D") : t;
   }
   if (d->t != O_ARR || !d->n) return -1; if (d->a[0]->t == O_NUM) return (int)d->a[0]->v; num = d->a[0]->t == O_REF ? d->a[0]->num : -1; for (i = 0; i < pdf.npages; i++) if (pdf.pages[i]->num == num) return i; return -1;
}
static void toc_read(toc_t *t, obj *n, int deep)
{
   int guard = 0; for (n = real(n); n->t == O_DICT && guard++ < 3000 && t->c < 3000; n = get(n, "Next"))
   {
      obj *s = get(n, "Title"), *d = get(n, "Dest"); int p; char b[260] = "", *e; const uint8_t *q = (uint8_t *)s->s; if (d->t == O_NULL) d = get(get(n, "A"), "D"); p = page_index(d);
      if (s->t == O_STR && p >= 0 && p < pdf.npages) { set_text(b, 200, q, s->n, s->n > 1 && q[0] == 0xfe && q[1] == 0xff ? 2 : 0); if (t->c == t->room) { t->room = t->room ? t->room * 2 : 64; t->n = realloc(t->n, t->room * sizeof(char *)); t->p = realloc(t->p, t->room * sizeof(int)); if (!t->n || !t->p) exit(1); } if ((e = malloc(strlen(b) + deep * 4 + 1))) { memset(e, ' ', deep * 4); strcpy(e + deep * 4, b); t->n[t->c] = e; t->p[t->c++] = p; } }
      if (deep < 4) toc_read(t, get(n, "First"), deep + 1);
   }
}
static int read_pdf(const char *path)
{
   static const char *const how[] = { "Move over the page   Up / Down", "A screen further   A", "Page   Left / Right, L1 / R1", "Larger or smaller   X", "Paper colour   Y", "Upright or on its side   Start", "Contents   Select", "Close   B" }; char extra[40], b[40], t[300]; int page = 0, i, seen = 0, r, shown = 0, waiting = 0, dirty = 1, land = 0; double from; float x = 0, y = 0, tx = 0, ty = 0; toc_t toc = { NULL, NULL, 0, 0 }; uint32_t t0 = now_ms(), last = t0;
   if (FT_Init_FreeType(&pg.ft)) return 1; r = pdf_open(path); if (r < 1) { pdf_close(); wait_say(r < 0 ? "This PDF is locked with a password." : "This PDF is damaged or not supported."); usleep(2200000); return 0; }
   fprintf(stderr, "[media] PDF: %d pages, opened in %u ms\n", pdf.npages, now_ms() - t0); cut = calloc(pdf.npages, 1); cuts = calloc(pdf.npages, sizeof(*cuts)); if (!cut || !cuts) return 1; from = place_get(path, extra, sizeof(extra)); if (from < 0) seen = -1; else { page = (int)from; if (page >= pdf.npages) page = 0; pv.view = atoi(extra) & 3; { const char *c = strchr(extra, ','); if (c) ty = atof(c + 1); } y = ty; }
   toc_read(&toc, get(get(pdf.root, "Outlines"), "First"), 0); title_of(path, t, sizeof(t)); *notice = 0; pv.want = page; pthread_create(&pv.t, NULL, pdf_thread, NULL);
   while (!stop)
   {
      uint32_t now = now_ms(), k = upkeep(keys(LEFT | RIGHT | L1 | R1), 1), h; sheet_t *s; int go = page, view = pv.view, note = notice_on(); float mx, my, dt = clampf((now - last) / 16.f, .5f, 6), was_x = x, was_y = y; last = now; if (seen < 0 && k) { seen = 1; k &= BTN_B; dirty = 1; }
      if (k & BTN_B) break; if (reader_keys(&k)) { x = y = tx = ty = 0; dirty = 1; pg.quit = pv.busy; } if (k & BTN_Y) dirty = 1; if (k & BTN_X) { view = (view + 1) & 3; notify("%s", T(views[view])); pg.quit = 1; pv.view = view; tx = ty = x = y = 0; dirty = 1; }
      if (k & SELECT && toc.c) { int c, near = 0; for (i = 0; i < toc.c; i++) if (toc.p[i] <= page) near = i; c = choose("Contents", toc.n, toc.c, near); if (c >= 0) go = toc.p[c]; key_held = 0xffff; dirty = 1; } else if (k & SELECT) notify("%s", T("This PDF has no contents list"));
      pthread_mutex_lock(&pv.lock); s = sheet_find(page, view, page_up); h = key_held; mx = s && s->w > PW() ? s->w - PW() : 0; my = s && s->h > PH() ? s->h - PH() : 0; if (s && land) { ty = y = my; land = 0; }
      if (s && !dimmed) { if (h & DOWN) ty += 11 * dt; if (h & UP) ty -= 11 * dt; if (mx > 1) { if (h & RIGHT) tx += 11 * dt; if (h & LEFT) tx -= 11 * dt; } }
      if (k & DOWN && s && y >= my - 1 && page + 1 < pdf.npages) { go = page + 1; } else if (k & UP && s && y < 1 && page > 0) { go = page - 1; land = 1; }
      if (k & BTN_A) { if (s && ty < my - 2) ty += PH() * .86f; else if (page + 1 < pdf.npages) go = page + 1; } if (k & (R1 | (mx > 1 ? 0 : RIGHT)) && page + 1 < pdf.npages) go = page + 1; if (k & (L1 | (mx > 1 ? 0 : LEFT)) && page > 0) go = page - 1;
      if (go != page) { page = go; if (!sheet_find(page, view, page_up)) pg.quit = 1; tx = ty = x = y = 0; pv.want = page; pv.ahead = page + 1 < pdf.npages ? page + 1 : -1; dirty = 1; pthread_mutex_unlock(&pv.lock); continue; }
      if (s) { tx = clampf(tx, 0, mx); ty = clampf(ty, 0, my); } pv.want = page; pv.ahead = page + 1 < pdf.npages && !osd.low ? page + 1 : -1; x += (tx - x) * .45f; y += (ty - y) * .45f; if (fabsf(tx - x) < .6f) x = tx; if (fabsf(ty - y) < .6f) y = ty;
      if (*notice && !note) { *notice = 0; dirty = 1; } if (s && !shown) dirty = 1;
      if (!s && (!waiting || dirty)) { shown = 0; waiting = 1; dirty = 0; pthread_mutex_unlock(&pv.lock); page_fill(0, 0, PW(), PH(), P_); snprintf(b, sizeof(b), T("Page %d"), page + 1); page_text(SANS, 18, lang_turn(b), (PW() - page_width(SANS, 18, b)) / 2, PH() / 2, D_, 0); notice_put(); screen_show(); continue; }
      if (s && (dirty || x != was_x || y != was_y)) { shown = 1; waiting = 0; dirty = 0; sheet_put(s, x, y); pthread_mutex_unlock(&pv.lock); snprintf(b, sizeof(b), " %d / %d ", page + 1, pdf.npages); { int w = page_width(SANS, 13, b) + 8; page_fill(PW() - w - 8, PH() - 28, w, 20, I_); page_text(SANS, 13, b, PW() - w - 4, PH() - 13, P_, 0); } if (seen < 0) keys_help(how, 8); notice_put(); screen_show(); continue; }
      pthread_mutex_unlock(&pv.lock); usleep(12000);
   }
   snprintf(extra, sizeof(extra), "%d,%d", pv.view, (int)ty); place_set(path, page, extra); pv.quit = 1; pg.quit = 1; pthread_join(pv.t, NULL); fprintf(stderr, "[media] slowest page %d ms\n", pv.slow); return 0;      /* the program ends here, so nothing is given back one by one */
}
static int book(const char *path)
{
   if (!fonts_open()) { wait_say("The letters are missing: retroarch/menu/fonts"); usleep(2000000); return 1; } reader_load(); { char b[300]; wait_open(title_of(path, b, sizeof(b))); }; return in_list(path, "pdf") ? read_pdf(path) : read_text(path);
}
