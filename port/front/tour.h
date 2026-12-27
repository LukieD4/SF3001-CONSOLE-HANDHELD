/* tour.h : the first-time tutorial. menu/tutorial.txt on the card says that it has been seen (the console has no clock battery and forgets everything else). Settings, Tutorial shows it again. Our own code. */
#define TOUR_SEEN "tutorial.txt"
typedef struct { const char *keys, *what; } tour_row;      /* keys: names of caps[] with & (together, drawn as +) or / between them; "=words" are plain words. Without keys, what is a paragraph; \n in it starts a new line */
static const struct { const char *title; int icon; tour_row row[5]; } tour_page[] = {      /* the words of the first and the last page are the owner's own */
   { "Hello, User!", ICON_PAD, { { "", "The capabilities of this console are very limited, i.e. No WiFi, Bluetooth, Clock Battery." }, { "", "My firmware (LukieD4) SF3001 was a modification derived from the standard 3000 model to provide a much more flush user experience considering the super-low-end hardware this device has." }, { "", "Press A to continue through the guide." }, { "", "All donations are welcome. Ko-fi.com/lukied4" } } },
   { "Sound", ICON_SOUND, { { "-Volume/+Volume", "Master" }, { "L2&Volume", "Music" } } },
   { "Light", ICON_SUN, { { "=Low Power Mode", "Settings > Low Power Mode" }, { "=Resolution", "Settings > Picture Detail" }, { "R2&Volume", "Brightness" } } },
   { "In a game", ICON_DISC, { { "Start&Select", "Tap: RetroArch Menu" }, { "Start&Select", "Hold: Console Menu" }, { "R2&Start", "Tap: Screenshot" }, { "R2&Start", "Hold: Record / Stop" } } },
   { "Music", ICON_NOTE, { { "L1&+Volume", "Next" }, { "L1&-Volume", "Previous" }, { "R1&+Volume", "Pause" }, { "R1&-Volume", "Stop" } } },
   { "Your card", ICON_INFO, { { "", "The console's factory card is cheap. A ticking timebomb for data-loss." }, { "", "The firmware would be liable to corruption and may fail to boot." }, { "", "Consider using SF3001_PC_APPLICATION.EXE found in MicroSD/." }, { "", "Thanks for your time, enjoy gayming." } } },
};
#define TOUR_PAGES (int)(sizeof(tour_page) / sizeof(*tour_page))
static int tour_keys(const char *s, int x, int cy, int all, uint32_t down)      /* draws them from x on, lit while pressed. Returns the end */
{
   static const struct { const char *name; uint32_t bit; int round; } caps[] = { { "A", BTN_A, 1 }, { "L1", L1, 0 }, { "R1", R1, 0 }, { "L2", L2, 0 }, { "R2", R2, 0 }, { "Start", START, 0 }, { "Select", SELECT, 0 }, { "Volume", 0, 0 } };
   unsigned i; char b[16]; if (*s == '=') return text_ink(FONT_MID, s + 1, x, cy - 11, all, 0, 240);
   while (*s)
   {
      int n = (int)strcspn(s, "&/"), w, lit; snprintf(b, sizeof(b), "%.*s", n, s); for (i = 0; i < sizeof(caps) / sizeof(*caps) - 1 && strcmp(caps[i].name, b); i++) {}
      w = caps[i].round ? 38 : (width(FONT_SMALL, b) + 28 + 7) / 8 * 8; lit = (down & caps[i].bit) != 0;
      pin_shape(x + w / 2, cy, w, 38, caps[i].round ? 19 : 10, lit ? all * 19 / 20 : all / 5, WHITE_INK);
      if (lit) { const char *p = b; int at = x + (w - width(FONT_SMALL, b)) / 2; while (*p) { const uint8_t *px; const mask_t *m = letter(FONT_SMALL, next_char(&p), &px); if (m->w) paint_ink(m, px, at + m->x, cy - 9 + m->y, all, INK(10, 11, 16)); at += m->adv; } }
      else text_ink(FONT_SMALL, b, x + (w - width(FONT_SMALL, b)) / 2, cy - 9, all, 0, 0);
      x += w; s += n; if (*s) { text_ink(FONT_SMALL, *s == '&' ? "+" : "/", x + (*s == '&' ? 7 : 9), cy - 9, all * 7 / 10, 0, 0); x += 24; s++; }
   }
   return x;
}
static int tour_text(const char *s, int x, int y, int all, int room)      /* a paragraph, cut between words. Returns where the next one starts */
{
   char l[200]; int n = 0;
   while (*s)
   {
      int k = (int)strcspn(s, " \n"), was = n; if (n + k + 2 > (int)sizeof(l)) break;
      if (n) l[n++] = ' ';
      memcpy(l + n, s, k); l[n += k] = 0;
      if (was && width(FONT_MID, l) > room) { l[was] = 0; text_ink(FONT_MID, l, x, y, all, 0, 0); y += 25; n = 0; continue; }      /* this word again, on the next line */
      s += k; if (*s == '\n') { text_ink(FONT_MID, l, x, y, all, 0, 0); y += 25; n = 0; s++; }
      while (*s == ' ') s++;
   }
   if (n) { text_ink(FONT_MID, l, x, y, all, 0, 0); y += 25; }
   return y + 13;
}
static void tour(uint32_t ms)      /* ms: where the waves are */
{
   int page = 0, k, i, y, done = 0, frames = 0; uint32_t held = 0xffff, was = 0, t0 = now_ms(), turned = t0, idle = t0, last = t0, drawn = 0, end = 0, osd_at = 0; play(SND_OPEN);
   while (!stop)
   {
      uint32_t t = now_ms(), b = buttons(), press = b & ~held; int all, body, still; held = b; if (pad_raw) idle = t;
      if (!osd.low) ms += t - last;
      last = t; if (t - osd_at > 250) { osd_at = t; osd_read(); }
      if (!done)
      {
         if (t - idle > 120000 || (osd.there && !osd.card)) { done = 1; end = t; }      /* nobody there: it comes again next time */
         else if (press & (BTN_A | RIGHT) && !(pad_raw & SELECT)) { if (page == TOUR_PAGES - 1) { if (press & RIGHT) continue; done = 2; end = t; play(SND_OPEN); } else { page++; turned = t; play(SND_SLIDE); } }
         else if (press & (BTN_B | LEFT)) { if (!page) { if (press & LEFT) continue; done = 2; end = t; } else { page--; turned = t; } play(SND_BACK); }
      }
      still = !done && t - turned > 500 && pad_raw == was && (osd.low || t - idle > 8000); if (still && t - drawn < 1000) { usleep(20000); continue; }      /* a still picture costs nothing */
      was = pad_raw; drawn = t; { float in = ease((t - t0) / 250.f) * (done ? 1 - ease((t - end) / 200.f) : 1); all = parts(in); body = parts(in * ease((t - turned) / 260.f)); }
      set_light(1); if (still || osd.low) backdrop_kept(ms, .55f); else backdrop(ms, 1, .55f);
      corner(1); fill_ink(72, 56, 710, 356, 26, all * 3 / 5, INK(10, 11, 16));
      paint_id(tour_page[page].icon + 1, 112, 80, body, WHITE_INK); text_ink(FONT_BIG, tour_page[page].title, 168, 85, body, 0, 560);
      for (k = 0, y = 134; k < 5 && tour_page[page].row[k].what; k++)
      {
         const tour_row *r = &tour_page[page].row[k]; int cy = 160 + k * 48;
         if (*r->keys) { tour_keys(r->keys, 112, cy, body, pad_raw); text_ink(FONT_MID, r->what, 370, cy - 11, body, 0, 390); } else y = tour_text(r->what, 114, y, body * 9 / 10, 636);
      }
      for (i = 0; i < TOUR_PAGES; i++) pin_shape(W / 2 - (TOUR_PAGES - 1) * 11 + i * 22, 434, 10, 10, 5, i == page ? all : all * 3 / 10, WHITE_INK);
      middle_ink(FONT_SMALL, page == TOUR_PAGES - 1 ? "Left / Right  Page        A  Done        B  Back" : page ? "Left / Right  Page        A  Next        B  Back" : "Left / Right  Page        A  Next        B  Skip", H - 30, all * 7 / 10, 0);
      frames++; screen_show(); if (done && t - end >= 200) break;
      usleep(12000);
   }
   if (done == 2) save_file(TOUR_SEEN, "1\n");
   fprintf(stderr, "[front] tutorial: %s at page %d of %d, %d pictures\n", done == 2 ? "closed" : "left", page + 1, TOUR_PAGES, frames);
}
