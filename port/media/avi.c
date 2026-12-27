/* avi.c : plays the console's own recordings (Motion JPEG, and the older ones with plain 16-bit pictures). One thread reads ahead, the main one draws in step with the sound */
typedef struct { uint32_t at, size; } piece_t;      /* top bit of size: sound */
typedef struct { int fd, w, h, rate, pages, mjpg, pack /* bytes in a block of compact sound */; double fps, shape; uint32_t movi, end; piece_t *p; int n, frames; } avi_t;
static void avi_close(avi_t *a) { if (a->fd >= 0) close(a->fd); free(a->p); memset(a, 0, sizeof(*a)); a->fd = -1; }
static void avi_piece(avi_t *a, int *room, uint32_t at, uint32_t size, int snd_) { if (a->n == *room) { void *q = realloc(a->p, (*room = *room ? *room * 2 : 8192) * sizeof(piece_t)); if (!q) return; a->p = q; } a->p[a->n].at = at; a->p[a->n++].size = size | (snd_ ? 0x80000000u : 0); if (!snd_) a->frames++; }
static int avi_open(avi_t *a, const char *path)
{
   uint8_t h[4096]; struct stat s; uint32_t i, l, pos; int room = 0, n; memset(a, 0, sizeof(*a)); a->fd = open(path, O_RDONLY); if (a->fd < 0 || fstat(a->fd, &s)) return 0;
   n = pread(a->fd, h, sizeof(h), 0); if (n < 512 || memcmp(h, "RIFF", 4) || memcmp(h + 8, "AVI ", 4)) { avi_close(a); return 0; }
   for (i = 12; i + 72 < (uint32_t)n; i += 2)
   {
      const uint8_t *p = h + i; if (!memcmp(p, "strh", 4) && !memcmp(p + 8, "vids", 4)) a->fps = le32(p + 28) ? (double)le32(p + 32) / le32(p + 28) : 0;
      if (!memcmp(p, "strf", 4) && le32(p + 4) >= 40) { a->w = le32(p + 12); a->h = le32(p + 16); a->mjpg = !memcmp(p + 24, "MJPG", 4); if (!a->mjpg && (le32(p + 24) != 3 || p[22] != 16)) a->w = 0; } else if (!memcmp(p, "strf", 4)) { a->rate = le32(p + 12); a->pack = p[8] == 17 && p[10] == 2 && (p[20] | p[21] << 8) == 1024 ? 1024 : 0; }
      if (!memcmp(p, "JUNK", 4) && !memcmp(p + 8, "SFbg", 4) && a->mjpg && le32(p + 12) <= 1024 && le32(p + 16) <= 1024) { a->w = le32(p + 12); a->h = le32(p + 16); }      /* the largest pictures in it */
      if (!memcmp(p, "vprp", 4)) { int y = p[28] | p[29] << 8, x = p[30] | p[31] << 8; if (x && y) a->shape = (double)x / y; }
      if (!memcmp(p, "movi", 4)) { a->movi = i; break; }
   }
   if (!a->movi || a->w < 16 || a->h < 16 || a->w > 1024 || a->h > 1024 || a->fps < 5 || a->fps > 130) { fprintf(stderr, "[media] not one of our recordings: %d x %d, %.2f\n", a->w, a->h, a->fps); avi_close(a); return 0; }
   if (a->shape < .5 || a->shape > 3) a->shape = (double)a->w / a->h;
   /* the index at the end, or, after a power cut, the list made by walking through the file */
   l = le32(h + a->movi - 4); pos = a->movi - 4 + l + 4; pos += pos & 1;
   if (l > 4 && pread(a->fd, h, 8, pos) == 8 && !memcmp(h, "idx1", 4) && le32(h + 4) < 32 << 20)
   {
      uint32_t k = le32(h + 4); uint8_t *x = malloc(k); if (x && pread(a->fd, x, k, pos + 8) == (ssize_t)k) { uint32_t base_ = k >= 16 && le32(x + 8) < a->movi ? a->movi : 0; for (i = 0; i + 16 <= k; i += 16) avi_piece(a, &room, base_ + le32(x + i + 8) + 8, le32(x + i + 12), x[i + 2] == 'w'); } free(x);
   }
   if (!a->n) for (pos = a->movi + 4; pos + 8 <= (uint64_t)s.st_size && pread(a->fd, h, 8, pos) == 8; ) { l = le32(h + 4); if (memcmp(h, "00d", 3) && memcmp(h, "01wb", 4)) break; if (pos + 8 + (uint64_t)l > (uint64_t)s.st_size) break; avi_piece(a, &room, pos + 8, l, h[2] == 'w'); pos += 8 + l + (l & 1); }
   return a->frames > 0;
}
/* One JPEG picture into 16-bit points, the bottom line first as in the older recordings */
typedef struct { struct jpeg_error_mgr e; jmp_buf back; } avi_err_t;
static void avi_bad(j_common_ptr c) { longjmp(((avi_err_t *)c->err)->back, 1); }
static void avi_quiet(j_common_ptr c, int l) { (void)c; (void)l; }
static int avi_jpeg(const uint8_t *d, uint32_t n, uint16_t *to, int w, int h)
{
   struct jpeg_decompress_struct c; avi_err_t e; uint8_t *line = malloc(1024 * 3); int x, sw, sh, row = 0; if (!line) return 0;      /* a recording that went from the menu into a game has pictures of two sizes: all are brought to w x h */
   c.err = jpeg_std_error(&e.e); e.e.error_exit = avi_bad; e.e.emit_message = avi_quiet; if (setjmp(e.back)) { jpeg_destroy_decompress(&c); free(line); return 0; }
   jpeg_create_decompress(&c); jpeg_mem_src(&c, (unsigned char *)d, n); jpeg_read_header(&c, TRUE); sw = c.image_width; sh = c.image_height; if (sw < 16 || sh < 16 || sw > 1024 || sh > 1024) longjmp(e.back, 1);
   c.out_color_space = JCS_RGB; c.dct_method = JDCT_IFAST; c.do_fancy_upsampling = FALSE; jpeg_start_decompress(&c);
   while (c.output_scanline < c.output_height) {
      uint16_t *o = to + (h - 1 - row) * w; const uint8_t *s = line; int y = c.output_scanline; jpeg_read_scanlines(&c, &line, 1); if (row >= h || (sh != h && row * sh / h != y)) continue;
      if (sw == w) for (x = 0; x < w; x++, s += 3) o[x] = (s[0] & 0xf8) << 8 | (s[1] & 0xfc) << 3 | s[2] >> 3; else for (x = 0; x < w; x++) { s = line + x * sw / w * 3; o[x] = (s[0] & 0xf8) << 8 | (s[1] & 0xfc) << 3 | s[2] >> 3; }
      for (row++; sh != h && row < h && row * sh / h == y; row++) memcpy(to + (h - 1 - row) * w, o, w * 2);
   }
   jpeg_finish_decompress(&c); jpeg_destroy_decompress(&c); free(line); return 1;
}
static int avi_picture(const avi_t *a, const piece_t *p, uint16_t *to)
{
   uint32_t n = p->size & 0x7fffffff; uint8_t *b; int ok; if (!a->mjpg) return n >= (uint32_t)a->w * a->h * 2 && pread(a->fd, to, a->w * a->h * 2, p->at) == a->w * a->h * 2;
   if (n < 100 || n > (uint32_t)a->w * a->h * 4 || !(b = malloc(n))) return 0;
   ok = pread(a->fd, b, n, p->at) == (ssize_t)n && avi_jpeg(b, n, to, a->w, a->h); free(b); return ok;
}
static int avi_still(const char *path, pic_t *p, double *length)
{
   avi_t a; int i, k = 0, x, y, ok = 0; uint16_t *b; memset(p, 0, sizeof(*p)); if (!avi_open(&a, path)) return 0;
   *length = a.frames / a.fps; b = malloc(a.w * a.h * 2);
   for (i = 0; i < a.n; i++) if (!(a.p[i].size >> 31)) { if (++k > a.frames / 3 && a.p[i].size > 100) break; }
   if (i == a.n) for (i = 0; i < a.n && (a.p[i].size >> 31 || a.p[i].size < 100); i++) {}
   if (b && i < a.n && avi_picture(&a, &a.p[i], b))
   {
      p->h = a.h; p->w = (int)(a.h * a.shape); if ((p->px = malloc(p->w * p->h * 3))) { ok = 1; for (y = 0; y < p->h; y++) for (x = 0; x < p->w; x++) { unsigned c = b[(a.h - 1 - y) * a.w + x * a.w / p->w]; uint8_t *d = p->px + (y * p->w + x) * 3; d[0] = (c >> 11) * 255 / 31; d[1] = (c >> 5 & 63) * 255 / 63; d[2] = (c & 31) * 255 / 31; } }
   }
   free(b); avi_close(&a); return ok;
}
/* compact sound (IMA ADPCM): a block of 1024 bytes is 1017 samples of both sides */
static void avi_unpack(const uint8_t *b, int16_t (*o)[2])
{
   static const int16_t steps[89] = { 7,8,9,10,11,12,13,14,16,17,19,21,23,25,28,31,34,37,41,45,50,55,60,66,73,80,88,97,107,118,130,143,157,173,190,209,230,253,279,307,337,371,408,449,494,544,598,658,724,796,876,963,1060,1166,1282,1411,1552,1707,1878,2066,2272,2499,2749,3024,3327,3660,4026,4428,4871,5358,5894,6484,7132,7845,8630,9493,10442,11487,12635,13899,15289,16818,18500,20350,22385,24623,27086,29794,32767 };
   static const int8_t turns[8] = { -1, -1, -1, -1, 2, 4, 6, 8 }; int c, i;
   for (c = 0; c < 2; c++)
   {
      const uint8_t *p = b + 4 * c; int was = (int16_t)(p[0] | p[1] << 8), at = p[2] > 88 ? 88 : p[2]; o[0][c] = was; p += 8;
      for (i = 0; i < 1016; i++) { int v = p[(i >> 3) * 8 + (i & 7) / 2] >> (i & 1) * 4 & 15, s = steps[at], by = s >> 3; if (v & 4) by += s; if (v & 2) by += s >> 1; if (v & 1) by += s >> 2; was += v & 8 ? -by : by; was = was > 32767 ? 32767 : was < -32768 ? -32768 : was; at += turns[v & 7]; at = at < 0 ? 0 : at > 88 ? 88 : at; o[i + 1][c] = was; }
   }
}
#define AHEAD_FRAMES 24
static struct { avi_t a; uint16_t *px[AHEAD_FRAMES]; int no[AHEAD_FRAMES]; volatile unsigned in, out; volatile int from, quit, ended; int room; conv_t *c; pthread_t t; } av;
static void *avi_reader(void *x)
{
   int i, k = 0; int16_t b[2048][2]; uint32_t pic = av.a.mjpg ? 100 : av.a.w * av.a.h * 2; (void)x;
   for (i = 0; i < av.a.n && k < av.from; i++) if (!(av.a.p[i].size >> 31)) k++;
   for (; i < av.a.n && !av.quit; i++)
   {
      uint32_t s = av.a.p[i].size & 0x7fffffff, at = av.a.p[i].at;
      if (av.a.p[i].size >> 31 && av.a.pack) for (; s >= 1024 && !av.quit; s -= 1024, at += 1024) { uint8_t z[1024]; if (pread(av.a.fd, z, 1024, at) != 1024) { av.quit = 2; break; } avi_unpack(z, b); conv_put(av.c, (const int16_t (*)[2])b, 1017); }
      else if (av.a.p[i].size >> 31) while (s && !av.quit) { uint32_t n = s > sizeof(b) ? sizeof(b) : s; if (pread(av.a.fd, b, n, at) != (ssize_t)n) { av.quit = 2; break; } conv_put(av.c, (const int16_t (*)[2])b, n / 4); s -= n; at += n; }
      else
      {
         if (s >= pic && !(av.a.mjpg && av.in != av.out && k < av.from + (st_heard / 48000. - .1) * av.a.fps))      /* too late to be seen: not worth unpacking */
         {
            while (av.in - av.out >= (unsigned)av.room && !av.quit && (st_hold || st_in - st_out > 9600)) usleep(4000);
            if (av.quit) break;
            if (av.in - av.out >= (unsigned)av.room) {}      /* no room, but the sound further on is needed first: without it the clock stands still. This picture is left out */
            else if (avi_picture(&av.a, &av.a.p[i], av.px[av.in % av.room])) { av.no[av.in % av.room] = k; __sync_synchronize(); av.in++; } else if (!av.a.mjpg) break;
         }
         k++;
      }
   }
   av.ended = 1; return NULL;
}
static void avi_start(int from, int held)
{
   st_hold = 1; st_quit = 0; usleep(15000); store_open(); av.from = from; av.in = av.out = 0; av.quit = av.ended = 0; conv_open(av.c, av.a.rate ? av.a.rate : 48000); pthread_create(&av.t, NULL, avi_reader, NULL);
   { uint32_t t = now_ms(); while (!stop && !av.ended && st_in < 14400 && now_ms() - t < 1500) usleep(5000); } st_heard = 0; st_hold = held;
}
static void avi_halt(void) { st_hold = 1; av.quit = 1; st_quit = 1; pthread_join(av.t, NULL); usleep(15000); st_quit = 0; }
static int avi_play(const char *path)
{
   int i, held = 0, code = 0, dw, dh, x0, x, y, shown = -1, last = -1, bars; uint32_t told, t0, wait0 = 0; double base_ = 0, now = 0; uint16_t xm[W], ym[H]; char b[300], c1[24], c2[24], l[64];
   wait_open(title_of(path, b, sizeof(b))); free(fade_old); fade_old = NULL;
   memset(&av, 0, sizeof(av)); av.a.fd = -1; av.c = malloc(sizeof(conv_t)); if (!av.c || !avi_open(&av.a, path)) { free(av.c); wait_say("This recording cannot be opened."); usleep(1500000); return 3; }
   av.room = av.a.w * av.a.h > 200000 ? 20 : AHEAD_FRAMES;
   for (i = 0; i < av.room; i++) if (!(av.px[i] = malloc(av.a.w * av.a.h * 2))) { wait_say("Not enough memory."); code = 1; }
   dh = H; dw = (int)(H * av.a.shape) & ~1; if (dw > W) { dw = W; dh = (int)(W / av.a.shape) & ~1; } x0 = (W - dw) / 2;
   for (x = 0; x < dw; x++) xm[x] = x * av.a.w / dw;
   for (y = 0; y < dh; y++) ym[y] = (dh - 1 - y) * av.a.h / dh;      /* stored bottom first */
   if (!code) avi_start(0, 0);
   told = t0 = now_ms();
   while (!stop && !code)
   {
      uint32_t t = now_ms(), k = upkeep(keys(LEFT | RIGHT), held); double to = -1, len = av.a.frames / av.a.fps; int use = -1, dirty = 0; (void)t0;
      now = base_ + st_heard / 48000. - (110 + snd_ahead) / 1000; if (now < base_) now = base_; if (now > len) now = len;
      if (k) told = t;
      if (k & BTN_B) break;
      if (k & (BTN_A | START)) { held = !held; st_hold = held; }
      if (k & (LEFT | RIGHT)) to = now + (k & LEFT ? -10 : 10); if (k & (L1 | R1)) to = now + (k & L1 ? -60 : 60);
      if (to >= 0 || (k & (LEFT | L1))) { if (to < 0) to = 0; if (to > len - 1) to = len > 1 ? len - 1 : 0; avi_halt(); base_ = (int)(to * av.a.fps) / av.a.fps; avi_start((int)(to * av.a.fps), held); shown = -1; continue; }
      while (av.out != av.in && av.no[av.out % av.room] <= now * av.a.fps + .5) { use = av.out % av.room; if (av.out + 1 != av.in && av.no[(av.out + 1) % av.room] <= now * av.a.fps + .5) av.out++; else break; }
      if (use < 0 && shown < 0 && av.out != av.in) use = av.out % av.room;      /* after a jump: something to look at */
      bars = held || t - told < 3000; if (use >= 0 && av.no[use] != shown) dirty = 1; if (bars != last || (bars && (int)now != (int)wait0)) dirty = 1;
      if (dirty && av.out != av.in)
      {
         const uint16_t *s = av.px[av.out % av.room]; shown = av.no[av.out % av.room]; wait0 = (uint32_t)now; last = bars;
         if (dw < W) { memset(fb.px, 0, (size_t)x0 * H * 2); memset(fb.px + (size_t)(x0 + dw) * H, 0, (size_t)(W - x0 - dw) * H * 2); }
         for (x = 0; x < dw; x++) { uint16_t *d = fb.px + (x0 + x) * H + H - 1 - (H - dh) / 2; const uint16_t *f = s + xm[x]; if (dh < H) memset(fb.px + (x0 + x) * H, 0, H * 2); if (x && xm[x] == xm[x - 1]) { memcpy(fb.px + (x0 + x) * H, fb.px + (x0 + x - 1) * H, H * 2); continue; } for (y = 0; y < dh; y++) d[-y] = f[ym[y] * av.a.w]; }
         if (bars) { fill(0, H - 74, W, 74, 0, .66f, 0); text_raw++; text(FONT_SMALL, title_of(path, b, sizeof(b)), 24, H - 66, .95f, 560); text_raw--; snprintf(l, sizeof(l), "%s / %s", clocked(now, c1), clocked(len, c2)); text(FONT_SMALL, l, W - 24 - width(FONT_SMALL, l), H - 66, .95f, 0); bar(24, H - 40, W - 48, now / len); text(FONT_SMALL, held ? "Paused      A  Play      Left / Right  10 s      L1 / R1  1 min      B  Back" : "A  Pause      Left / Right  10 s      L1 / R1  1 min      B  Back", 24, H - 24, .6f, 0); }
         screen_show();
      }
      else usleep(4000);
      if (av.ended && st_in == st_out && av.in - av.out <= 1 && !held) break;
   }
   if (!code || av.t) avi_halt();
   snd_feed = NULL; for (i = 0; i < AHEAD_FRAMES; i++) free(av.px[i]); free(av.c); avi_close(&av.a); play(SND_BACK); return code;
}
