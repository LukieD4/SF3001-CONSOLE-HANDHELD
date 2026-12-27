/* album.c : a wall of small pictures, and one picture at a time. Recordings open in avi.c */
#define ACROSS 4
#define DOWN_ 3
static int avi_play(const char *path);
static const char *short_date(long s, char *b)
{
   static const char mon[][4] = { "Jan", "Feb", "Mar", "Apr", "May", "Jun", "Jul", "Aug", "Sep", "Oct", "Nov", "Dec" }; time_t t = s; struct tm m; *b = 0; if (s < SET_TIME) return b;
   gmtime_r(&t, &m); sprintf(b, T("%d %s %d, %d:%02d"), m.tm_mday, T(mon[m.tm_mon]), m.tm_year + 1900, m.tm_hour, m.tm_min); return b;
}
static const char *caption(int i, char *b, size_t n)      /* "Silent Hill (Europe) 2026-12-26 20.31.05": only the name, the time is shown apart */
{
   char *d, *e; size_t l; title_of(list.f[i].path, b, n); l = strlen(b);
   if (l > 20 && b[l - 20] == ' ' && b[l - 15] == '-' && b[l - 6] == '.') b[l - 20] = 0; else if (l > 14 && b[l - 14] == '-' && b[l - 7] == '-' && isdigit((uint8_t)b[l - 1])) b[l - 14] = 0;
   if ((d = strstr(b, " (")) && d > b && (e = strrchr(b, ')'))) memmove(d, e + 1, strlen(e + 1) + 1);
   return b;
}
static const kind_t *album_kind; static int shots_seen = -1;
/* a screenshot was taken while this is open: read the folder again, and stay on the same picture. Returns its new place */
static int list_again(int sel)
{
   files_t l; char *path = sel >= 0 && sel < list.n ? strdup(list.f[sel].path) : NULL; int i, to = 0; files_of(&l, album_kind);
   for (i = 0; i < l.n; i++) if (path && !strcmp(l.f[i].path, path)) to = i;
   for (i = 0; i < list.n; i++) free(list.f[i].path);
   free(list.f); free(path); list = l; return to;
}
static int new_shots(void) { int n = osd.there && osd.shots != shots_seen; if (n) shots_seen = osd.shots; return n && !strcmp(album_kind->kind, "shots"); }
static int ask(const char *what, const char *name)      /* a yes or no window over whatever is on screen */
{
   uint16_t *was = malloc(W * H * 2); const uint16_t *shown = fb.mem + (size_t)W * H * ((fb.page + fb.pages - 1) % fb.pages); int yes = -1; if (!was) return 0;
   memcpy(was, shown, W * H * 2); play(SND_OPEN);
   while (!stop && yes < 0)
   {
      uint32_t k = upkeep(keys(0), 0); memcpy(fb.px, was, W * H * 2); fill(152, 150, 550, 172, 26, .9f, INK(10, 11, 16)); middle(FONT_MID, what, 176, 1); text_raw++; text(FONT_SMALL, name, 152 + (550 - (width(FONT_SMALL, name) > 490 ? 490 : width(FONT_SMALL, name))) / 2, 216, .7f, 490); text_raw--; middle(FONT_SMALL, "A  Delete      B  Keep", 278, .75f);
      screen_show(); if (k & BTN_A) yes = 1; if (k & BTN_B) yes = 0; usleep(20000);
   }
   free(was); return yes > 0;
}
static int remove_file(int i)
{
   char b[300]; if (!ask("Delete this for good?", title_of(list.f[i].path, b, sizeof(b)))) { play(SND_BACK); return 0; }
   if (unlink(list.f[i].path)) { fprintf(stderr, "[media] could not delete: %s\n", strerror(errno)); return 0; }
   card_settle(); list_drop(i); play(SND_BACK); return 1;
}
static int step_from(int i, int by, int round)      /* the next picture that is not locked, or the same one */
{
   int n = i, k; for (k = 0; k < list.n; k++) { n += by; if (round) n = (n + list.n) % list.n; if (n < 0 || n >= list.n) break; if (!lock_keeps(list.f[n].path)) return n; }
   return i;
}
/* one picture; returns the one that was on screen last */
#define FULLS 3
static struct { uint64_t key; int ok; uint32_t used; side_t big, fit; } full[FULLS];
static int full_find(uint64_t key) { int i; for (i = 0; i < FULLS; i++) if (full[i].key == key) return i; return -1; }
static void full_take(uint64_t now, uint64_t next)      /* the worker's answer, in the place of the one that is needed least */
{
   int i, b = -1; uint64_t key = job.key; int ok = job.ok; side_t big, fit; if (job.what != J_FULL || !job.done) { job_answer(); return; }
   big = job.big; fit = job.fit; memset(&job.big, 0, sizeof(big)); memset(&job.fit, 0, sizeof(fit)); job_answer(); if (ok < 0) { side_free(&big); side_free(&fit); return; }
   for (i = 0; i < FULLS; i++) if ((full[i].key != now || !now) && (full[i].key != next || !next) && (b < 0 || full[i].used < full[b].used)) b = i;
   if (b < 0) b = 0; side_free(&full[b].big); side_free(&full[b].fit); full[b].key = key; full[b].ok = ok; full[b].big = big; full[b].fit = fit; full[b].used = ++small_clock;
}
static int viewer(int i, int own)
{
   int show = 0, zoom = 0, dirty = 1, dir = 1, had = -1, moving = 0; uint32_t told = now_ms(), turned = told, asked = told; float x = 0, y = 0, z = 1, tz = 1, tx = 0, ty = 0; char b[300], c[340], d[40]; uint64_t have = 0; char seen[900] = ""; int photos = !strcmp(album_kind->kind, "photos");
   while (!stop && list.n)
   {
      uint32_t t = now_ms(), k = upkeep(keys(UP | DOWN | LEFT | RIGHT | L1 | R1), !show); int by = 0, fw, fh, bars, f, n, w, h, other; float v; uint64_t key, next = 0; small_t *s;
      if (new_shots()) { i = list_again(i); dirty = 1; told = t; }
      if (k & BTN_B || (strcmp(seen, list.f[i].path) && lock_keeps(list.f[i].path))) { play(SND_BACK); break; }      /* one that is open stays open when the time is up */
      snprintf(seen, sizeof(seen), "%s", list.f[i].path);
      if (k & BTN_A) { zoom = (zoom + 1) % 4; play(SND_MOVE); } if (k & BTN_Y) { show = !show; turned = t; told = t; zoom = 0; play(SND_OPEN); }
      if (k & BTN_X && own) { if (remove_file(i)) { if (i >= list.n) i = list.n - 1; if (!list.n) break; } dirty = 1; told = t; }
      if (k & (L1 | R1) || (!zoom && k & (LEFT | RIGHT))) by = k & (R1 | RIGHT) ? 1 : -1;
      key = key_of(&list.f[i]);
      if (show && t - turned > 5000 && full_find(key) >= 0) by = 1;
      if (by) { i = step_from(i, by, show); dir = by; turned = t; key = key_of(&list.f[i]); }
      if (have != key) { have = key; had = -1; zoom = 0; z = tz = 1; x = y = tx = ty = 0; dirty = 1; turned = asked = t; }
      /* the worker: this picture first, then the next one, then the one before */
      other = i + dir; if (show) other = (other + list.n) % list.n; if (other >= 0 && other < list.n && other != i) next = key_of(&list.f[other]);
      if (job.done) full_take(key, next);
      f = full_find(key);
      if (f < 0) { if (!job.what) job_give(J_FULL, &list.f[i], key, 0, photos); else if (job.key != key || job.what != J_FULL) pic_stop = 1; }
      else
      {
         full[f].used = ++small_clock;
         if (!job.what && !zoom) { if (next && full_find(next) < 0) job_give(J_FULL, &list.f[other], next, 0, photos); else { other = i - dir; if (!show && FULLS > 2 && other >= 0 && other < list.n && full_find(next = key_of(&list.f[other])) < 0) job_give(J_FULL, &list.f[other], next, 0, photos); } }
      }
      if (f != had) { had = f; dirty = 1; turned = t; }
      if (f >= 0 && !full[f].ok) { scene_put(); middle(FONT_MID, "This picture cannot be opened.", 220, .8f); text_raw++; middle(FONT_SMALL, title_of(list.f[i].path, b, sizeof(b)), 256, .6f); text_raw--; help("L1 / R1  Next      B  Back"); screen_show(); usleep(60000); continue; }
      s = f < 0 ? small_get(key) : NULL; w = f >= 0 ? full[f].big.w : s && !s->bad && s->w ? s->w : W; h = f >= 0 ? full[f].big.h : s && !s->bad && s->h ? s->h : H; if (f < 0) zoom = 0;
      { pic_t q = { w, h, NULL }; pic_fit(&q, W, H, &fw, &fh); } tz = zoom == 0 ? 1 : zoom == 1 ? 2 : zoom == 2 ? 3.5f : 6;
      if (zoom) { uint32_t q = key_held; float sp = 26 / tz; if (!dimmed) { tx += (q & RIGHT ? sp : 0) - (q & LEFT ? sp : 0); ty += (q & DOWN ? sp : 0) - (q & UP ? sp : 0); } } else tx = ty = 0;
      { float mx = fw * tz > W ? (fw - W / tz) / 2 : 0, my = fh * tz > H ? (fh - H / tz) / 2 : 0; tx = clampf(tx, -mx, mx); ty = clampf(ty, -my, my); }
      v = .35f; z += (tz - z) * v; x += (tx - x) * v; y += (ty - y) * v; if (fabsf(tz - z) < .01f) z = tz; if (fabsf(tx - x) < .2f) x = tx; if (fabsf(ty - y) < .2f) y = ty;
      n = z != tz || x != tx || y != ty; if (moving && !n) dirty = 1; moving = n;      /* sharp again when it stands still */
      bars = t - told < 3500 && !show; if (k) { if (!bars) dirty = 1; told = t; bars = !show; }
      if (f < 0 && t - asked < 60 && had < 0 && !k) { usleep(8000); continue; }      /* most are there at once: no flash of the small one */
      if (dirty || z != tz || x != tx || y != ty || f < 0)
      {
         /* the visible part of the picture, and where it goes */
         float vw = W / z, vh = H / z, l = fw / 2.f + x - vw / 2, u = fh / 2.f + y - vh / 2, r = l + vw, e = u + vh; int dx, dy, dw, dh; if (l < 0) l = 0; if (u < 0) u = 0; if (r > fw) r = fw; if (e > fh) e = fh;
         dw = (int)((r - l) * z + .5f); dh = (int)((e - u) * z + .5f); if (dw > W) dw = W; if (dh > H) dh = H; dx = (W - dw) / 2; dy = (H - dh) / 2;
         memset(fb.px, 0, W * H * 2);
         if (f >= 0) { float st = w / (fw * z); if (full[f].fit.px && st > 1.35f) side_draw(&full[f].fit, l, u, 1 / z, dx, dy, dw, dh, moving); else side_draw(&full[f].big, l * w / fw, u * h / fh, st, dx, dy, dw, dh, moving); }
         else
         {
            if (s && !s->bad)      /* the small one, enlarged, until the real one is there */
            {
               static uint32_t px[TW * TH]; side_t q = { TW, TH, px }; float g = (float)TW / fw, st; int j, cw = fw, ch = fh; if (fh * g < TH) g = (float)TH / fh; st = g; cw = (int)(TW / g); ch = (int)(TH / g); if (cw > fw) cw = fw; if (ch > fh) ch = fh;
               for (j = 0; j < TW * TH; j++) { unsigned v5 = s->px[j]; px[j] = (v5 >> 11) * 255 / 31 << 16 | (v5 >> 5 & 63) * 255 / 63 << 8 | (v5 & 31) * 255 / 31; }
               side_draw(&q, 0, 0, st, (W - cw) / 2, (H - ch) / 2, cw, ch, 0);
            }
            if (t - asked > 300) { int j; for (j = 0; j < 3; j++) fill(W / 2 - 25 + j * 20, bars ? H - 72 : H - 30, 10, 10, 5, .35f + .6f * ((t / 220) % 3 == (uint32_t)j), WHITE_INK); }
         }
         if (bars) { fill(0, H - 44, W, 44, 0, .62f, 0); short_date(list.f[i].when, d); caption(i, b, sizeof(b)); snprintf(c, sizeof(c), "%d / %d   %s", i + 1, list.n, b); text_raw++; text(FONT_SMALL, c, 20, H - 31, .95f, 330); text_raw--; help(own ? "A  Zoom      Y  Slide show      X  Delete      B  Back" : "A  Zoom      L1 / R1  Next      Y  Slide show      B  Back"); }
         screen_show(); dirty = bars; if (f < 0) usleep(40000);
      }
      else usleep(16000);
   }
   return i;
}
/* what the worker should do next: pictures on the screen first, then the rest of the album, near ones first. first..last: on the screen */
static uint64_t tried[64]; static int ntried;      /* could not be opened: not again and again */
static int was_tried(uint64_t key) { int i; for (i = 0; i < 64; i++) if (tried[i] == key) return 1; return 0; }
static void album_work(int sel, int first, int last, int recs, int calm)
{
   static int copied = 0; static uint64_t swept; int i, k, photos = !strcmp(album_kind->kind, "photos"); uint64_t key;
   for (i = first; i < last && i < list.n; i++) if (!small_have(key = key_of(&list.f[i])) && !small_get(key)) { if (!job.what) job_give(J_SMALL, &list.f[i], key, recs, 0); else if (job.what != J_SMALL) pic_stop = 1; return; }
   if (job.what || !calm || osd.low || th.fd < 0) return;
   key = list.n ? key_of(&list.f[0]) + list.n : 0; if (key == swept) goto copies;
   for (k = 1; k < list.n; k++) for (i = sel + k; i >= sel - k; i -= 2 * k) if (i >= 0 && i < list.n && thumb_line(key_of(&list.f[i])) < 0 && !was_tried(key_of(&list.f[i])) && !small_have(key_of(&list.f[i]))) { tried[ntried++ & 63] = key_of(&list.f[i]); job_give(J_SMALL, &list.f[i], key_of(&list.f[i]), recs, 0); return; }
   swept = key; copied = 0;
copies:      /* and last, the copies of large photos */
   while (photos && copied < list.n) { int l; i = copied++; key = key_of(&list.f[i]); l = thumb_line(key); if (l >= 0 && (double)th.line[l].w * th.line[l].h > BIG_FILE) { char c[80]; small_name(c, key); if (access(c, R_OK)) { job_give(J_COPY, &list.f[i], key, 0, 1); return; } } }
}
static int album(const char *kind)
{
   int recs = !strcmp(kind, "recs"), own = strcmp(kind, "photos"), sel = 0, dirty = 1, i; float top = 0; char b[300], c[60], d[40]; uint32_t moved = now_ms();
   album_kind = kind_find(kind); shots_seen = osd.shots; thumbs_open(kind);
   while (!stop)
   {
      uint32_t press = upkeep(keys(UP | DOWN | LEFT | RIGHT | L1 | R1), 1), t = now_ms(); int was, row, first, last; float to;
      if (new_shots()) { sel = list_again(sel); dirty = 1; }
      { static int shut_was; int shut = lock_shut(); if (shut != shut_was) { shut_was = shut; dirty = 1; } }      /* the padlocks come or go */
      was = sel; if (press) moved = t;
      if (press & BTN_B) { play(SND_BACK); break; }
      if (press & LEFT) sel--; if (press & RIGHT) sel++; if (press & UP && sel >= ACROSS) sel -= ACROSS; if (press & DOWN) sel = sel + ACROSS < list.n ? sel + ACROSS : sel / ACROSS < (list.n - 1) / ACROSS ? list.n - 1 : sel; if (press & L1) sel -= ACROSS * DOWN_; if (press & R1) sel += ACROSS * DOWN_;
      if (sel >= list.n) sel = list.n - 1; if (sel < 0) sel = 0;      /* also when there is nothing left */
      if (sel != was) { play(SND_MOVE); dirty = 1; }
      if (press & (BTN_A | BTN_X) && list.n && lock_keeps(list.f[sel].path)) { lock_ask(wave_at, lock_veils(list.f[sel].path) ? T(VEILED) : caption(sel, b, sizeof(b)), list.f[sel].path); press = 0;      /* it only unblocks */ screen_fade(); key_held = 0xffff; idle_at = moved = now_ms(); dirty = 2; }
      if (press & BTN_A && list.n) { play(SND_OPEN); screen_fade(); if (recs) { pic_stop = 1; avi_play(list.f[sel].path); } else sel = viewer(sel, own); screen_fade(); key_held = 0xffff; dirty = 2; moved = now_ms(); }
      if (press & BTN_X && own && list.n) { remove_file(sel); dirty = 2; }
      if (sel >= list.n) sel = list.n - 1; if (sel < 0) sel = 0;
      row = sel / ACROSS; to = row < (int)top ? row : row > top + DOWN_ - 1 ? row - DOWN_ + 1 : top; if (to != roundf(to) && row >= top && row <= top + DOWN_ - 1) to = roundf(top);
      i = list.n ? (list.n - 1) / ACROSS - DOWN_ + 1 : 0; if (i < 0) i = 0; if (to > i) to = i;      /* no empty rows after deleting */
      if (to != top) { top += (to - top) * .4f; if (fabsf(to - top) < .01f) top = to; dirty = 1; }
      first = (int)top * ACROSS; last = first + ACROSS * (DOWN_ + 1);
      if (job.done) { if (job.what == J_FULL) full_take(0, 0); else if (job_answer() == J_SMALL && !dirty) dirty = 1; }
      album_work(sel, first, last, recs, t - moved > 600);
      if (!dirty) { usleep(20000); continue; }
      scene_put(); snprintf(c, sizeof(c), "%d", list.n); heading(recs ? ICON_CAMERA : ICON_PHOTO, album_kind->name, c); corner(1);
      if (!list.n) { middle(FONT_MID, "Nothing here yet.", 220, .7f); if (!strcmp(kind, "shots")) middle(FONT_SMALL, "R2 + Start takes a screenshot anywhere.", 256, .55f); if (recs) middle(FONT_SMALL, "Hold R2 + Start to record, anywhere.", 256, .55f); }
      for (i = first; i < last && i < list.n; i++)
      {
         int x = 27 + i % ACROSS * (TW + 16), y = 62 + (int)((i / ACROSS - top) * (TH + 14)); small_t *s; int shut = lock_keeps(list.f[i].path); float in = clampf((H - 44 - y) / 60.f, 0, 1); if (y < 20 || y > H - 50) continue;
         if (y + TH > H - 44) in *= .4f;
         if (i == sel) fill(x - 5, y - 5, TW + 10, TH + 10, 8, .95f, WHITE_INK);
         s = shut ? NULL : small_have(key_of(&list.f[i])); if (shut) { fill(x, y, TW, TH, 0, i == sel ? 1 : in, 0); text(FONT_SMALL, VEILED, x + (TW - width(FONT_SMALL, VEILED)) / 2, y + TH / 2 - 9, in, 0); continue; }      /* white on black, whatever it is */
         if (!s || s->bad) fill(x, y, TW, TH, 0, i == sel ? 1 : .5f, INK(16, 18, 26));
         if (s && !s->bad) small_draw(s->px, x, y, i == sel ? 1 : .86f * in); else stamp((s ? ICON_INFO : recs ? ICON_CAMERA : ICON_PHOTO) + 1, x + TW / 2 - 20, y + TH / 2 - 20, .3f);
         if (recs && s && !s->bad) { clocked(s->len, d); fill(x + TW - width(FONT_SMALL, d) - 18, y + TH - 26, width(FONT_SMALL, d) + 12, 20, 6, .7f, 0); text(FONT_SMALL, d, x + TW - width(FONT_SMALL, d) - 12, y + TH - 25, 1, 0); }
      }
      if (list.n) { char e[380]; caption(sel, b, sizeof(b)); short_date(list.f[sel].when, d); if (lock_veils(list.f[sel].path)) snprintf(b, sizeof(b), "%s", T(VEILED)), *d = 0; snprintf(e, sizeof(e), "%s%s%s", b, *d ? "    " : "", d); shade = .6f; text_raw++; text(FONT_SMALL, e, 24, H - 32, .95f, 480); text_raw--; shade = 0; }
      help(!list.n ? "B  Back" : own ? "A  Open      X  Delete      B  Back" : "A  Open      B  Back"); screen_show(); dirty = dirty == 2 ? 1 : 0;
   }
   job_end(); return 0;
}
