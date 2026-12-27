/* lock.h : the 18+ lock. Shared by the menu and the media program. Our own code.
 *   menu/lock.txt    "1 ROUNDS SALT HASH", written by the PC app, which alone sets, changes and removes the passcode. No file: no lock
 *   /tmp/lock_open   there while the lock is open: until the console sleeps or is switched off
 *   /tmp/lock_tries  wrong tries, and until when to wait
 * Locked: PDFs with rating:explicit among their keywords, and files without a rating whose name, folder or title says 18+, 18 plus, adult only or nsfw.
 * Nothing is encrypted: it keeps somebody with the console in hand out, not somebody with the card in a PC. */
#define LOCK_OPEN "/tmp/lock_open"
#define LOCK_TRIES "/tmp/lock_tries"
#define PIN 4
static struct { int on /* 1 yes, -1 the file is damaged: stays shut */, rounds; uint8_t salt[16], hash[32]; } lk;

static void sha_block(uint32_t *h, const uint8_t *p)
{
   static const uint32_t k[64] = { 0x428a2f98, 0x71374491, 0xb5c0fbcf, 0xe9b5dba5, 0x3956c25b, 0x59f111f1, 0x923f82a4, 0xab1c5ed5, 0xd807aa98, 0x12835b01, 0x243185be, 0x550c7dc3, 0x72be5d74, 0x80deb1fe, 0x9bdc06a7, 0xc19bf174, 0xe49b69c1, 0xefbe4786, 0x0fc19dc6, 0x240ca1cc, 0x2de92c6f, 0x4a7484aa, 0x5cb0a9dc, 0x76f988da, 0x983e5152, 0xa831c66d, 0xb00327c8, 0xbf597fc7, 0xc6e00bf3, 0xd5a79147, 0x06ca6351, 0x14292967,
      0x27b70a85, 0x2e1b2138, 0x4d2c6dfc, 0x53380d13, 0x650a7354, 0x766a0abb, 0x81c2c92e, 0x92722c85, 0xa2bfe8a1, 0xa81a664b, 0xc24b8b70, 0xc76c51a3, 0xd192e819, 0xd6990624, 0xf40e3585, 0x106aa070, 0x19a4c116, 0x1e376c08, 0x2748774c, 0x34b0bcb5, 0x391c0cb3, 0x4ed8aa4a, 0x5b9cca4f, 0x682e6ff3, 0x748f82ee, 0x78a5636f, 0x84c87814, 0x8cc70208, 0x90befffa, 0xa4506ceb, 0xbef9a3f7, 0xc67178f2 };
   uint32_t w[64], v[8]; int i;
#define ROR(x, n) ((x) >> (n) | (x) << (32 - (n)))
   for (i = 0; i < 16; i++) w[i] = (uint32_t)p[i * 4] << 24 | p[i * 4 + 1] << 16 | p[i * 4 + 2] << 8 | p[i * 4 + 3];
   for (; i < 64; i++) w[i] = w[i - 16] + (ROR(w[i - 15], 7) ^ ROR(w[i - 15], 18) ^ w[i - 15] >> 3) + w[i - 7] + (ROR(w[i - 2], 17) ^ ROR(w[i - 2], 19) ^ w[i - 2] >> 10);
   memcpy(v, h, 32);
   for (i = 0; i < 64; i++)
   {
      uint32_t a = v[7] + (ROR(v[4], 6) ^ ROR(v[4], 11) ^ ROR(v[4], 25)) + ((v[4] & v[5]) ^ (~v[4] & v[6])) + k[i] + w[i], b = (ROR(v[0], 2) ^ ROR(v[0], 13) ^ ROR(v[0], 22)) + ((v[0] & v[1]) ^ (v[0] & v[2]) ^ (v[1] & v[2]));
      memmove(v + 1, v, 28); v[4] += a; v[0] = a + b;
   }
#undef ROR
   for (i = 0; i < 8; i++) h[i] += v[i];
}
static void sha_short(const uint8_t *d, int n, uint8_t *out)      /* up to 55 bytes */
{
   uint8_t b[64] = { 0 }; uint32_t h[8] = { 0x6a09e667, 0xbb67ae85, 0x3c6ef372, 0xa54ff53a, 0x510e527f, 0x9b05688c, 0x1f83d9ab, 0x5be0cd19 }; int i;
   memcpy(b, d, n); b[n] = 0x80; b[62] = n >> 5; b[63] = n << 3; sha_block(h, b); for (i = 0; i < 32; i++) out[i] = h[i / 4] >> (24 - i % 4 * 8);
}
static int unhex(const char *s, uint8_t *to, int n) { int i; unsigned v; for (i = 0; i < n; i++) { if (!isxdigit((uint8_t)s[i * 2]) || !isxdigit((uint8_t)s[i * 2 + 1]) || sscanf(s + i * 2, "%2x", &v) != 1) return 0; to[i] = v; } return !s[n * 2]; }
static void lock_load(void)
{
   char a[40] = "", b[72] = ""; int v = 0; FILE *h = fopen(MINE "lock.txt", "r"); memset(&lk, 0, sizeof(lk)); if (!h) { lk.on = errno == ENOENT ? 0 : -1; return; }
   lk.on = fscanf(h, "%d %d %32s %64s", &v, &lk.rounds, a, b) == 4 && v == 1 && lk.rounds >= 0 && lk.rounds <= 100000 && unhex(a, lk.salt, 16) && unhex(b, lk.hash, 32) ? 1 : -1; fclose(h);
}
static int lock_right(const char *pin)
{
   uint8_t b[32 + 16 + PIN], h[32]; int i, bad = 0; if (lk.on < 1) return 0; memcpy(b + 32, lk.salt, 16); memcpy(b + 48, pin, PIN); sha_short(b + 32, 16 + PIN, h);
   for (i = 0; i < lk.rounds; i++) { memcpy(b, h, 32); sha_short(b, sizeof(b), h); } for (i = 0; i < 32; i++) bad |= h[i] ^ lk.hash[i]; return !bad;
}
static int lock_shut(void) { return lk.on && access(LOCK_OPEN, F_OK); }      /* is it shut now? */
__attribute__((unused)) static void lock_again(void) { unlink(LOCK_OPEN); }

/* ---- what is locked */
static int lock_marked(const char *s)      /* does a name say it? */
{
   char b[1000]; const char *p; int n = 0; while (*s && n < 998) { int c = tolower((uint8_t)*s++); if (c == '_' || c == '-') c = ' '; if (c == ' ' && n && b[n - 1] == ' ') continue; b[n++] = c; } b[n] = 0;
   if (strstr(b, "nsfw") || strstr(b, "adult only") || strstr(b, "adults only")) return 1;
   for (p = b; (p = strstr(p, "18")); p += 2) { const char *q = p + 2; if (p > b && (isdigit((uint8_t)p[-1]) || p[-1] == '.')) continue; if (*q == ' ') q++; if (*q == '+' || (!strncmp(q, "plus", 4) && !isalpha((uint8_t)q[4]))) return 1; }
   return 0;
}
static int lock_word(const char *b, const char *key, char *to, int most)      /* the text after a key of the PDF's description: (text) or <hex> */
{
   const char *p = strstr(b, key); int n = 0, deep = 0; *to = 0; if (!p) return 0; p += strlen(key); while (*p == ' ' || *p == '\n' || *p == '\r') p++;
   if (*p == '(') for (p++; *p && n < most - 1; p++) { if (*p == '\\' && p[1]) p++; else if (*p == '(') deep++; else if (*p == ')' && !deep--) break; to[n++] = *p; }
   else if (*p == '<') { unsigned v; for (p++; isxdigit((uint8_t)*p) && isxdigit((uint8_t)p[1]) && n < most - 1; p += 2) if (sscanf(p, "%2x", &v) == 1 && v && v < 0xfe) to[n++] = v; }      /* two bytes a letter: the empty halves are left out */
   to[n] = 0; return n;
}
static int lock_pdf(const char *path, char *title, int most)      /* 1 explicit, 0 another rating, -1 none. Reads three small pieces of the file */
{
   static char b[24577]; int d = open(path, O_RDONLY | O_CLOEXEC), n, i, rated = -1; long at, info = 0; off_t end; char *p, *q, w[600]; unsigned long first, many; *title = 0; if (d < 0) return -1;
   end = lseek(d, 0, SEEK_END); if (end < 100 || (n = pread(d, b, 1024, end > 1024 ? end - 1024 : 0)) < 60) goto out;
   for (i = 0; i < n; i++) if (!b[i]) b[i] = ' '; b[n] = 0; for (p = NULL, q = b; (q = strstr(q, "startxref")); q++) p = q; if (!p || !(q = strstr(b, "/Info"))) goto out; at = strtol(p + 9, NULL, 10); info = strtol(q + 5, NULL, 10);
   if (at < 9 || info < 1 || (n = pread(d, b, 64, at)) < 40) goto out; b[n] = 0; if (strncmp(b, "xref", 4)) goto out;
   first = strtoul(b + 4, &p, 10); many = strtoul(p, &p, 10); while (*p == ' ' || *p == '\r' || *p == '\n') p++; if (first || (unsigned long)info >= many) goto out;
   if (pread(d, w, 20, at + (p - b) + info * 20) != 20) goto out; w[10] = 0; if ((n = pread(d, b, sizeof(b) - 1, strtol(w, NULL, 10))) < 20) goto out;
   for (i = 0; i < n; i++) if (!b[i]) b[i] = ' '; b[n] = 0; if (strtol(b, NULL, 10) != info) goto out; if ((p = strstr(b, "endobj"))) *p = 0;
   lock_word(b, "/Title", title, most); if (lock_word(b, "/Keywords", w, sizeof(w))) rated = strcasestr(w, "rating:explicit") ? 1 : strcasestr(w, "rating:") ? 0 : -1;
out:
   close(d); return rated;
}
static int lock_is(const char *path)      /* is this one for behind the lock? */
{
   char t[400] = ""; const char *e = strrchr(path, '.'); int r = -1; if (!lk.on) return 0;
   if (e && !strcasecmp(e, ".pdf") && (r = lock_pdf(path, t, sizeof(t))) >= 0) return r;
   if (!strncmp(path, CARD, sizeof(CARD) - 1)) path += sizeof(CARD) - 1; return lock_marked(path) || lock_marked(t);
}
__attribute__((unused)) static int lock_keeps(const char *path) { return lock_shut() && lock_is(path); }      /* may it not be shown now? */
__attribute__((unused)) static void lock_sift(files_t *l) { int i, n = 0; if (!lock_shut()) return; for (i = 0; i < l->n; i++) if (lock_is(l->f[i].path)) free(l->f[i].path); else l->f[n++] = l->f[i]; l->n = n; }      /* leaves out what is locked */

/* ---- the passcode screen: every digit is a button. Cross: up 0, right 1, down 2, left 3. Round ones: top 4, right 5, bottom 6, left 7. Shoulders: left 8, right 9 */
#define PADS (UP | RIGHT | DOWN | LEFT)
static int pin_digit(uint32_t b) { static const uint32_t k[] = { UP, RIGHT, DOWN, LEFT, BTN_Y, BTN_B, BTN_A, BTN_X, L1 | L2, R1 | R2 }; int i; for (i = 0; i < 10; i++) if (b & k[i]) return i; return -1; }
static void pin_shape(int cx, int cy, int w, int h, int r, int s, uint32_t ink)      /* s: 0 to 256. A rectangle with round corners and smooth edges; each kind is worked out once */
{
   static struct { mask_t m; uint8_t *b; int r; } all[16]; int i, x, y; for (i = 0; i < 15 && all[i].b && (all[i].m.w != w || all[i].m.h != h || all[i].r != r); i++) {}
   if (!all[i].b || all[i].m.w != w || all[i].m.h != h || all[i].r != r)
   {
      free(all[i].b); if (!(all[i].b = malloc(w * h))) return; all[i].m.w = w; all[i].m.h = h; all[i].r = r;
      for (x = 0; x < w; x++) for (y = 0; y < h; y++) { float dx = fabsf(x + .5f - w / 2.f) - (w / 2.f - r), dy = fabsf(y + .5f - h / 2.f) - (h / 2.f - r); dx = dx > 0 ? dx : 0; dy = dy > 0 ? dy : 0; all[i].b[x * h + y] = (uint8_t)(255 * clampf(r + .5f - sqrtf(dx * dx + dy * dy), 0, 1)); }
   }
   paint_ink(&all[i].m, all[i].b, cx - w / 2, cy - h / 2, s, ink);
}
static void pin_text(int font, int c, int cx, int cy, int s, uint32_t ink) {
   const uint8_t *b; const mask_t *m = letter(font, c, &b);
#ifdef TITLE_FAULT      /* the bench: leave digits out now and then, as the console did */
   if (font == FONT_BIG && s == 256) { static int k; if (++k % 11 == 0 || k % 53 < 2) return; }
#endif
   paint_ink(m, b, cx - m->w / 2, cy - m->h / 2, s, ink);
}
static int pin_lost(int digit, int cx, int cy) { const uint8_t *b; const mask_t *m = letter(FONT_BIG, '0' + digit, &b); int of, bad = points_missing(fb.px, m, b, cx - m->w / 2, cy - m->h / 2, &of); return bad * 2 > of; }      /* the white digit is not in the finished picture */
static void pin_key(int digit, int cx, int cy, int w, int h, int r, int in, uint32_t held)
{
   int on = pin_digit(held) == digit; if (on) paint_id(HALO, cx - 90, cy - 90, in / 2, WHITE_INK);
   pin_shape(cx, cy, w, h, r, on ? in * 19 / 20 : in / 5, WHITE_INK); pin_text(FONT_BIG, '0' + digit, cx, cy, in, on ? INK(10, 11, 16) : WHITE_INK);
}
static void lock_note_tries(int n, uint32_t until) { FILE *h = fopen(LOCK_TRIES, "w"); if (h) { fprintf(h, "%d %u\n", n, until); fclose(h); } }
static int lock_ask(uint32_t ms, const char *name)      /* 1: open now. ms: where the waves are */
{
   static const int8_t dir[4][2] = { { 0, -1 }, { 1, 0 }, { 0, 1 }, { -1, 0 } }; static const char face[] = "YBAX"; char pin[PIN + 1] = "", b[80]; int n = 0, tries = 0, i, ok = 0, done = 0; uint32_t held = 0xffff, t0 = now_ms(), idle = t0, osd_at = 0, until = 0, bad = 0, last = t0, end = 0; int wipe = 0, frames = 0, again, lost = 0, still = 0, all, soft, dot_x; FILE *h;
   if (!lock_shut()) return 1;
   if ((h = fopen(LOCK_TRIES, "r"))) { if (fscanf(h, "%d %u", &tries, &until) != 2) tries = 0; fclose(h); }
   play(SND_OPEN);
   while (!stop)
   {
      uint32_t t = now_ms(), k = buttons(), press = k & ~held, lit = k; int wait = tries && (int32_t)(until - t) > 0, d, x = 0; float in, out;
      if (press & PADS && held & PADS) press &= ~PADS;      /* the thumb rolls over to the next side */
      held = k; if (k) idle = t; if (!osd.low) ms += t - last; last = t; if (t - osd_at > 250) { osd_at = t; osd_read(); }
      if (!done)
      {
         if (press & START || t - idle > 60000 || (osd.there && !osd.card)) { done = 1; end = t; play(SND_BACK); }
         else if (press & SELECT && n) { pin[--n] = 0; play(SND_BACK); }
         else if (!wait && lk.on > 0 && (!bad || t - bad > 450) && (d = pin_digit(press)) >= 0 && n < PIN) { pin[n++] = '0' + d; pin[n] = 0; play(SND_MOVE); }
      }
      in = ease((t - t0) / 220.f); out = done ? 1 - ease((t - end) / 180.f) : 1; in *= out; if (wait || lk.on < 0) lit = 0;
      all = parts(in); soft = all * 17 / 20; if (bad && t - bad < 450) { float a = (t - bad) / 450.f; x = (int)(14 * (1 - a) * sinf(a * 22)); } dot_x = W / 2 - 54 + x; /* all numbers first: nothing below keeps a decimal one */
      set_light(1); backdrop(ms, 1, .55f); corner(1);
      paint_id(ICON_LOCK + 1, W / 2 - 20, 30, all * 19 / 20, WHITE_INK); middle_ink(FONT_BIG, "Enter passcode", 78, all, all / 2); if (name && *name) middle_ink(FONT_SMALL, name, 116, all * 7 / 10, all * 7 / 20);
      pin_shape(214, 288, 216, 216, 108, all / 10, WHITE_INK); pin_shape(640, 288, 216, 216, 108, all / 10, WHITE_INK);
      for (i = 0; i < 4; i++)
      {
         pin_key(i, 214 + dir[i][0] * 56, 288 + dir[i][1] * 56, 54, 54, 13, all, lit); pin_key(4 + i, 640 + dir[i][0] * 56, 288 + dir[i][1] * 56, 54, 54, 27, all, lit);
         pin_text(FONT_SMALL, face[i], 640 + dir[i][0] * 95, 288 + dir[i][1] * 95, all * 3 / 5, WHITE_INK);
      }
      pin_key(8, 150, 142, 128, 38, 19, all, lit); pin_key(9, 704, 142, 128, 38, 19, all, lit); text_ink(FONT_SMALL, "L", 66, 134, all * 3 / 5, 0, 0); text_ink(FONT_SMALL, "R", 780, 134, all * 3 / 5, 0, 0);
      if (bad && t - bad < 450) {} else if (wipe) { wipe = n = 0; *pin = 0; }
      for (i = 0; i < PIN; i++) { int r = i < n ? 9 : 7; pin_shape(dot_x + i * 36, 288, r * 2, r * 2, r, i < n ? all : all * 3 / 10, bad && t - bad < 450 ? RED_INK : WHITE_INK); }
      if (lk.on < 0) middle_ink(FONT_SMALL, "Set a new one", 320, soft, 0), middle_ink(FONT_SMALL, "with the PC app", 340, soft, 0); else if (wait) { snprintf(b, sizeof(b), "Wait %u s", (until - t + 999) / 1000); middle_ink(FONT_SMALL, b, 322, soft, 0); } else if (bad && t - bad < 2500) middle_ink(FONT_SMALL, "Wrong passcode", 322, soft, 0);
      middle_ink(FONT_SMALL, "Select  Erase        Start  Back", H - 32, all * 3 / 5, 0);
      if (all == 256) for (i = 0; i < 10; i++)      /* is every digit there? Only the missing one is painted again, before anyone sees it */
      {
         int kx = i < 4 ? 214 + dir[i][0] * 56 : i < 8 ? 640 + dir[i - 4][0] * 56 : i == 8 ? 150 : 704, ky = i < 8 ? 288 + dir[i & 3][1] * 56 : 142;
         if (pin_digit(lit) == i) continue;      /* pressed: a dark digit on white */
         for (again = 0; again < 8 && pin_lost(i, kx, ky); again++) { lost++; pin_text(FONT_BIG, '0' + i, kx, ky, all, WHITE_INK); }
         if (again == 8) still++;
      }
      frames++; screen_show();
      if (done && t - end >= 180) break;
      if (!done && n == PIN && !wipe)      /* the last dot is on the screen by now */
      {
         if (lock_right(pin)) { int f = open(LOCK_OPEN, O_WRONLY | O_CREAT, 0600); if (f >= 0) close(f); unlink(LOCK_TRIES); ok = done = 1; end = now_ms(); play(SND_OPEN); }
         else { wipe = 1; bad = now_ms() | 1; until = bad; if (++tries % 5 == 0) until = bad + (tries / 5 > 10 ? 10 : tries / 5) * 30000u; lock_note_tries(tries, until); play(SND_BACK); }
      }
      usleep(12000);
   }
   fprintf(stderr, "[front] passcode screen: %d pictures, %d digits that were missing and drawn again, %d stayed away\n", frames, lost, still); memset(pin, 0, sizeof(pin)); return ok;
}
