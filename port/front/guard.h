/* guard.h : the Parental controls page of the menu: who the console is for, and which games are allowed all the same. Behind the passcode. Our own code. */
static const char *const age_title[] = { "Unlocked", "Child", "Teen", "Adult" };
static const char *const age_say[] = { "Everything opens without a passcode", "Safe games. Without a rating: hidden until you allow it", "Up to questionable. The passcode opens one thing", "Explicit asks the passcode. Then open until you press Select" };
typedef struct { const every_t *e; int level, on; } shelf_t; static shelf_t *shelf; static int nshelf;      /* what the chosen age does not get by itself */
static int by_shelf(const void *a, const void *b)      /* without a rating first: those need a parent */
{
   const shelf_t *x = a, *y = b; int i = x->level >= 0, j = y->level >= 0; return i != j ? i - j : path_cmp(x->e->title, y->e->title);
}
static void shelf_fill(int who)
{
   int i, was = age, v; free(shelf); nshelf = 0; if (!(shelf = malloc((nevery + 1) * sizeof(*shelf)))) return; age = who;
   for (i = 0; who && i < nevery; i++) { v = age_game(every[i].path, sys[every[i].sys].name); if (age_over(v) || (who == AGE_CHILD && v < 0)) { shelf[nshelf].e = &every[i]; shelf[nshelf].level = v; shelf[nshelf++].on = fine_find(every[i].path) >= 0; } }
   age = was; qsort(shelf, nshelf, sizeof(*shelf), by_shelf);
}
static int shelf_on(void) { int i, n = 0; for (i = 0; i < nshelf; i++) n += shelf[i].on; return n; }
static void shelf_turn(int i, int on) { int k; if (shelf[i].on == on) return; shelf[i].on = on; if (on) fine_add(shelf[i].e->path); else if ((k = fine_find(shelf[i].e->path)) >= 0) fine_drop(k); }
static void guard_save(int who)
{
   size_t room = 1, k = 0; int i; char w[16], *b; snprintf(w, sizeof(w), "%s\n", age_word[who]); save_file("parental.txt", w);
   for (i = 0; i < nfine; i++) room += strlen(fine[i]) + 1; if (!(b = malloc(room))) return; *b = 0; for (i = 0; i < nfine; i++) k += sprintf(b + k, "%s\n", fine[i]); save_file("allowed.txt", b); free(b);
}
static int guard(uint32_t ms)      /* 1: something changed */
{
#define GROWS 9
   int who = age, row = age, list = 0, at = 0, top = 0, changed = 0, i, y, done = 0; uint32_t held = 0xffff, was = 0, t0 = now_ms(), idle = t0, last = t0, drawn = 0, end = 0, osd_at = 0, next = 0, moved = t0; char b[120]; shelf_fill(who);
   while (!stop)
   {
      uint32_t t = now_ms(), k = buttons(), press = k & ~held; int all, still, by;
      if (k != held) next = t + 380; else if (k & (UP | DOWN | L1 | R1) && (int32_t)(t - next) >= 0) { press = k & (UP | DOWN | L1 | R1); next = t + 85; }
      held = k; if (pad_raw) idle = t; if (!osd.low) ms += t - last; last = t; if (t - osd_at > 250) { osd_at = t; osd_read(); }
      if (press) moved = t;
      by = press & DOWN ? 1 : press & UP ? -1 : 0;
      if (done) {} else if (t - idle > 60000 || (osd.there && !osd.card)) { done = 1; end = t; }      /* nobody there: not left open */
      else if (list)
      {
         by = press & R1 ? GROWS : press & L1 ? -GROWS : by; i = at + by; i = i >= nshelf ? nshelf - 1 : i < 0 ? 0 : i; if (i != at) { at = i; play(SND_MOVE); }
         if (at < top) top = at; if (at > top + GROWS - 1) top = at - GROWS + 1;
         if (press & BTN_A) { shelf_turn(at, !shelf[at].on); changed = 1; play(SND_OPEN); } else if (press & BTN_Y) { int on = shelf_on() < nshelf; for (i = 0; i < nshelf; i++) shelf_turn(i, on); changed = 1; play(SND_OPEN); } else if (press & BTN_B) { list = 0; play(SND_BACK); }
      }
      else
      {
         i = row + by; if (i >= 0 && i <= 3 + (nshelf > 0) && i != row) { row = i; play(SND_MOVE); }
         if (press & BTN_A) { if (row == 4) { list = 1; at = top = 0; } else if (who != row) { who = row; changed = 1; shelf_fill(who); } play(SND_OPEN); } else if (press & BTN_B) { done = 1; end = t; play(SND_BACK); }
      }
      still = !done && t - moved > 500 && pad_raw == was && (osd.low || t - idle > 8000); if (still && t - drawn < 1000) { usleep(20000); continue; }
      was = pad_raw; drawn = t; all = parts(ease((t - t0) / 250.f) * (done ? 1 - ease((t - end) / 200.f) : 1));
      set_light(1); if (still || osd.low) backdrop_kept(ms, .55f); else backdrop(ms, 1, .55f);
      corner(1); fill_ink(72, 56, 710, 356, 26, all * 3 / 5, INK(10, 11, 16));
      if (!list)
      {
         paint_id(ICON_LOCK + 1, 104, 66, all, WHITE_INK); text_ink(FONT_BIG, "Parental controls", 156, 72, all, 0, 0);
         for (i = 0; i < 4 + (nshelf > 0); i++)
         {
            int on = i == who, s = i == row ? all : all * 13 / 20; y = 122 + i * 56; if (i == row) fill_ink(92, y - 4, 670, 52, 14, all / 8, WHITE_INK);
            if (i < 4) { pin_shape(124, y + 22, 22, 22, 11, s, WHITE_INK); pin_shape(124, y + 22, 18, 18, 9, all, INK(24, 26, 34)); if (on) pin_shape(124, y + 22, 12, 12, 6, s, WHITE_INK); text_ink(FONT_MID, age_title[i], 156, y, s, 0, 0); text_ink(FONT_SMALL, age_say[i], 156, y + 25, s * 3 / 4, 0, 590); }
            else { int n = shelf_on(); snprintf(b, sizeof(b), T("%d allowed, %d not"), n, nshelf - n); text_ink(FONT_MID, "Choose allowed games", 156, y, s, 0, 0); text_ink(FONT_SMALL, b, 156, y + 25, s * 3 / 4, 0, 590); }
         }
         middle_ink(FONT_SMALL, "A  Choose        B  Done", H - 32, all * 3 / 5, 0);
      }
      else
      {
         text_ink(FONT_MID, who == AGE_CHILD ? "Allowed for a child" : who == AGE_TEEN ? "Allowed for a teen" : "Allowed for adults, without the passcode", 104, 74, all, 0, 0); snprintf(b, sizeof(b), T("%d of %d"), at + 1, nshelf); text_ink(FONT_SMALL, b, 750 - width(FONT_SMALL, b), 78, all * 7 / 10, 0, 0);
         for (i = top; i < nshelf && i < top + GROWS; i++)
         {
            const char *v = shelf[i].level < 0 ? "No rating" : shelf[i].level == 1 ? "Questionable" : shelf[i].level ? "Explicit" : "Safe"; int s = i == at ? all : all * 13 / 20; y = 112 + (i - top) * 32;
            if (i == at) fill_ink(92, y - 3, 670, 31, 10, all / 8, WHITE_INK);
            pin_shape(118, y + 12, 20, 20, 5, s, WHITE_INK); if (!shelf[i].on) pin_shape(118, y + 12, 16, 16, 3, all, INK(24, 26, 34)); else for (by = 0; by < 13; by++) pin_shape(112 + by, y + 12 + (by < 4 ? by : 7 - by) * 9 / 10, 3, 4, 1, all, INK(10, 11, 16));
            text_raw++; text_ink(FONT_MID, shelf[i].e->title, 142, y, s, 0, 460); text_raw--; text_ink(FONT_SMALL, v, 750 - width(FONT_SMALL, v), y + 4, s * 3 / 4, 0, 0);
         }
         middle_ink(FONT_SMALL, "A  Allow or not        Y  All or none        L1 / R1  Page        B  Back", H - 32, all * 3 / 5, 0);
      }
      screen_show(); if (done && t - end >= 200) break;
      usleep(t - idle > 4000 ? 42000 : 12000);
   }
   if (changed) { guard_save(who); fprintf(stderr, "[front] parental controls: %s, %d allowed\n", age_word[who], nfine); }
   return changed;
}
