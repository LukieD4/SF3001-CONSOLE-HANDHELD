/* movie.c : films, through the console's own player library, which has the video chip do the work.
 * The film is on a layer of its own below ours. Ours is switched to 32 bits, see-through, and only carries the words and the bar. */
#include <hcuapi/dis.h>
#include <ffplayer.h>
#define FP(X) X(int, hcplayer_init, (HCPlayerLogLevel)) X(void *, hcplayer_create, (HCPlayerInitArgs *)) X(void, hcplayer_stop2, (void *, bool, bool)) X(void, hcplayer_play, (void *)) X(void, hcplayer_pause, (void *)) X(void, hcplayer_resume, (void *)) \
   X(int, hcplayer_seek, (void *, int64_t)) X(int64_t, hcplayer_get_duration, (void *)) X(int64_t, hcplayer_get_position, (void *)) X(int, hcplayer_set_display_rect, (void *, struct vdec_dis_rect *)) X(int, hcplayer_change_rotate_type, (void *, rotate_type_e)) \
   X(int, hcplayer_get_cur_video_stream_info, (void *, HCPlayerVideoInfo *)) X(int, hcplayer_get_audio_streams_count, (void *)) X(int, hcplayer_change_audio_track, (void *, int))
static struct {
#define X(r, n, a) r (*n) a;
   FP(X)
#undef X
} fp;
/* ---- subtitles: a .srt file with the film's name */
typedef struct { double from, to; char *s; } line_t;
static line_t *subs; static int nsubs;
static double srt_time(const char *s) { int h, m, x, k; return sscanf(s, "%d:%d:%d%*[,.]%d", &h, &m, &x, &k) == 4 ? h * 3600 + m * 60 + x + k / 1000. : -1; }
static void subs_load(const char *path)
{
   char p[900], *b, *l, *next; const char *dot = strrchr(path, '.'); size_t n; int room = 0; static const char *const e[] = { ".srt", ".en.srt", ".SRT" }; unsigned i;
   for (i = 0, b = NULL; i < 3 && !b && dot; i++) { snprintf(p, sizeof(p), "%.*s%s", (int)(dot - path), path, e[i]); b = (char *)file_load(p, 4 << 20, &n); }
   if (!b) return;
   for (l = b; l && *l; l = next)
   {
      char *a, *w; double f, t; if ((next = strchr(l, '\n'))) *next++ = 0; if (!(a = strstr(l, "-->")) || !next) continue;
      f = srt_time(l); t = srt_time(a + 3); if (f < 0 || t < f) continue;
      for (w = l = next; *next && *next != '\n' && *next != '\r'; ) { char *q = next; next = strchr(next, '\n'); if (next) next++; else next = q + strlen(q); while (q < next) { if (*q == '<') { while (q < next && *q != '>') q++; q++; } else if (*q == '\r') q++; else *w++ = *q++; } }
      if (w > l && w[-1] == '\n') w--;
      *w = 0; if (nsubs == room) { void *q = realloc(subs, (room = room ? room * 2 : 512) * sizeof(line_t)); if (!q) break; subs = q; } subs[nsubs].from = f; subs[nsubs].to = t; subs[nsubs++].s = l;
   }
   fprintf(stderr, "[media] %d subtitles\n", nsubs);
}
/* ---- our layer, see-through: everything is drawn twice, over black and over white, and the difference tells how solid it is */
static struct { uint32_t *px; uint16_t *a, *b; int on; } glass;
static void glass_flush(void)
{
   if (fb.copy) { uint32_t *d = (uint32_t *)fb.hw; const uint32_t *s = glass.px + W * H; int i; for (i = 0; i < W * H; i++) d[i] = *--s; }
#ifdef __mips__
   cacheflush((char *)fb.hw, W * H * 4, DCACHE);
#endif
}
static void glass_plate(int from, int to)      /* what stands on page 2 comes over the film, or leaves it: solid from..to, 0 to 255. The colours are there already, only the top byte changes */
{
   uint32_t t0 = now_ms(), v; int i, a; do { v = film_ms ? 240 : now_ms() - t0; if (v > 240) v = 240; a = from + (to - from) * (int)v / 240; for (i = 0; i < W * H; i++) glass.px[i] = (glass.px[i] & 0xffffff) | (uint32_t)a << 24; glass_flush(); } while (v < 240);
}
static void glass_fill(const uint16_t *s, int a) { int i; for (i = 0; i < W * H; i++) { uint32_t c = s[i]; glass.px[i] = (uint32_t)a << 24 | (c >> 11) * 255 / 31 << 16 | (c >> 5 & 63) * 255 / 63 << 8 | (c & 31) * 255 / 31; } }
static int glass_open(void)
{
   uint16_t *third = fb.mem + (size_t)W * H * 2; uint16_t sc[4] = { H, W, H, W }; struct fb_var_screeninfo v = fb.var; if (!(glass.a = malloc(W * H * 2)) || !(glass.b = malloc(W * H * 2)) || fb.size < (size_t)W * H * 4) return 0;
   v.bits_per_pixel = 32; v.xres = v.xres_virtual = H; v.yres = v.yres_virtual = W; v.yoffset = 0; v.blue.offset = 0; v.green.offset = 8; v.red.offset = 16; v.transp.offset = 24; v.red.length = v.green.length = v.blue.length = v.transp.length = 8;
   if (fb.pages == 3)      /* our picture goes to page 2 first: the two pages before it become the see-through one */
   {
      if (screen_seen() != third) memcpy(third, screen_seen(), W * H * 2);
      fb.page = 2; fb.px = third; screen_flip(); glass.px = (uint32_t *)fb.mem; glass_fill(third, 255); glass_flush();
   }
   else memset(fb.hw, 0, W * H * 4);
   if (ioctl(fb.fd, FBIOPUT_VSCREENINFO, &v)) { fprintf(stderr, "[media] no 32-bit screen: %s\n", strerror(errno)); return 0; }
   ioctl(fb.fd, 0x20000d04U, 1); ioctl(fb.fd, 0x80080d00U, sc); glass.px = (uint32_t *)fb.mem; ioctl(fb.fd, FBIOPAN_DISPLAY, &v); if (fb.pages == 3) { glass_plate(255, 0); memset(glass.px, 0, W * H * 4); glass_flush(); } return 1;
}
static void glass_shut(void)      /* the background comes over the film, which can stop behind it */
{
   uint16_t *third = fb.mem + (size_t)W * H * 2; if (fb.pages != 3) return;
   memcpy(third, plate, W * H * 2); page_out(2); glass_fill(plate, 0); glass_plate(0, 255);
}
static int glass_close(void)      /* back to three pages of 16 bits: page 2 is shown until the other two are filled again */
{
   uint16_t sc[4] = { H, W, H, W }; if (fb.pages != 3) { close(fb.fd); munmap(fb.hw, fb.size); free(fb.copy); return screen_open(); }
   fb.var.yoffset = 2 * W; if (ioctl(fb.fd, FBIOPUT_VSCREENINFO, &fb.var)) { fprintf(stderr, "[media] no 16-bit screen: %s\n", strerror(errno)); return 0; }
   ioctl(fb.fd, FBIOPAN_DISPLAY, &fb.var); ioctl(fb.fd, 0x20000d04U, 1); ioctl(fb.fd, 0x80080d00U, sc); fb.page = 0; fb.px = fb.mem; return 1;
}
static void glass_put(void (*draw)(void), int from, int to)      /* lines from..to of the picture */
{
   uint16_t *was = fb.px; int x, i, lo = H - to, hi = H - from;
   if (draw) { fb.px = glass.a; for (x = 0; x < W; x++) memset(glass.a + x * H + lo, 0, (hi - lo) * 2); draw(); fb.px = glass.b; for (x = 0; x < W; x++) memset(glass.b + x * H + lo, 255, (hi - lo) * 2); draw(); fb.px = was; }
   for (x = 0; x < W; x++)
   {
      const uint16_t *a = glass.a + x * H, *b = glass.b + x * H; uint32_t *d = glass.px + x * H; if (!draw) { memset(d + lo, 0, (hi - lo) * 4); continue; }
      for (i = lo; i < hi; i++)
      {
         int g0 = a[i] >> 5 & 63, g1 = b[i] >> 5 & 63, s = 63 - (g1 - g0), r, g, l; if (s <= 0) { d[i] = 0; continue; } if (s > 63) s = 63;
         r = (a[i] >> 11) * 255 / 31 * 63 / s; g = g0 * 255 / s; l = (a[i] & 31) * 255 / 31 * 63 / s; if (r > 255) r = 255; if (g > 255) g = 255; if (l > 255) l = 255; d[i] = (uint32_t)(s * 255 / 63) << 24 | r << 16 | g << 8 | l;
      }
   }
   glass_flush();
}
static struct { double pos, len; int held, shape, turn, tracks, track; char title[300]; const char *sub, *say; } mv;
static void movie_bar(void)
{
   char l[80], a[24], b[24]; fill(0, H - 78, W, 78, 0, .7f, 0); text_raw++; text(FONT_SMALL, mv.title, 24, H - 70, .95f, 560); text_raw--; snprintf(l, sizeof(l), "%s / %s", clocked(mv.pos, a), clocked(mv.len, b)); text(FONT_SMALL, l, W - 24 - width(FONT_SMALL, l), H - 70, .95f, 0);
   bar(24, H - 44, W - 48, mv.len > 0 ? mv.pos / mv.len : 0); text(FONT_SMALL, mv.say ? mv.say : mv.held ? "Paused    A  Play    Left / Right  10 s    L1 / R1  1 min    Y  Shape    X  Turn    Select  Sound track    B  Back" : "A  Pause    Left / Right  10 s    L1 / R1  1 min    Y  Shape    X  Turn    Select  Sound track    B  Back", 24, H - 26, .65f, W - 48);
}
static void movie_sub(void)
{
   char b[600], *l, *n; int rows = 1, y; const char *p; if (!mv.sub) return; text_raw++; snprintf(b, sizeof(b), "%s", mv.sub); for (p = b; *p; p++) rows += *p == '\n'; if (rows > 3) rows = 3;
   y = H - 92 - rows * 28; for (l = b; l && rows--; l = n, y += 28) { int w; if ((n = strchr(l, '\n'))) *n++ = 0; w = width(FONT_MID, l); if (w > W - 60) w = W - 60; fill((W - w) / 2 - 10, y - 2, w + 20, 28, 6, .55f, 0); text(FONT_MID, l, (W - w) / 2, y, 1, W - 60); }
   text_raw--;
}
static int dis_fd = -1;
static void movie_shape(void *p, const HCPlayerVideoInfo *v)      /* the video chip thinks in 1920 x 1080 for the whole panel */
{
   struct vdec_dis_rect r; dis_aspect_mode_t m; float w = W, h = H, k; int pw, ph, px, py, e; memset(&r, 0, sizeof(r)); memset(&m, 0, sizeof(m));
   m.distype = DIS_TYPE_HD; m.tv_mode = DIS_TV_16_9; m.dis_mode = DIS_NORMAL_SCALE; m.active_mode = DIS_SCALE_ACTIVE_IMMEDIATELY; if (dis_fd >= 0 && ioctl(dis_fd, DIS_SET_ASPECT_MODE, &m)) fprintf(stderr, "[media] shape refused: %s\n", strerror(errno));
   if (mv.shape != 1 && v->width > 0 && v->height > 0) { float vw = v->width, vh = v->height; if (mv.shape == 2) vw = vh * 4 / 3; else if (mv.shape == 3) vw = vh * 16 / 9; k = W / vw; if (vh * k > H) k = H / vh; w = vw * k; h = vh * k; }
   /* the panel is on its side: across the film is down the panel */
   pw = (int)(h * 1920 / H); ph = (int)(w * 1080 / W); px = (1920 - pw) / 2; py = (1080 - ph) / 2;
   r.src_rect.w = 1920; r.src_rect.h = 1080; r.dst_rect.x = px & ~1; r.dst_rect.y = py & ~1; r.dst_rect.w = pw & ~1; r.dst_rect.h = ph & ~1; e = fp.hcplayer_set_display_rect(p, &r);
   fprintf(stderr, "[media] film %d x %d, %.2f a second, type %d; shape %d -> %d,%d %d x %d (%d)\n", v->width, v->height, v->frame_rate, v->codec_id, mv.shape, r.dst_rect.x, r.dst_rect.y, r.dst_rect.w, r.dst_rect.h, e);
}
/* The player is not ours and may never come back from a call. Without a sign of life for a while, or when B is held, this ends the program, and the menu returns */
static volatile uint32_t alive_at; static volatile int guard_on;
static void *guard(void *x)
{
   uint32_t b = 0; (void)x; while (guard_on) { uint32_t t = now_ms(), quiet = t - alive_at; if (!(buttons() & BTN_B)) b = 0; else if (!b) b = t | 1; if (quiet < 0x80000000u && (quiet > 15000 || (quiet > 1500 && b && t - b > 600))) { fprintf(stderr, "[media] the player does not answer (%u ms): leaving\n", quiet); tell("menu 0"); _exit(0); } usleep(100000); } return NULL;
}
static int movie(const char *path)
{
   static const char *const shapes[] = { "as the film is", "the whole screen", "4:3", "16:9" }; int q, code = 0, ready = 0, over = 0, last_bar = -1, i, done = 0, bad = 0; void *p = NULL, *lib; double from, asked = -1; uint32_t told, t0, drawn = 0, jump_at = 0, saved; const char *last_sub = NULL, *why = NULL; char extra[24]; HCPlayerVideoInfo vi; struct { HCPlayerInitArgs a; char room[512]; } in;      /* the console's library is a little newer than the header: leave it zeros to read */
   uint32_t say_at = 0, shape_at = 0; int shown = 0;
   title_of(path, mv.title, sizeof(mv.title)); wait_open(mv.title); from = place_get(path, extra, sizeof(extra)); if (sscanf(extra, "%d,%d", &mv.shape, &mv.turn) != 2) { FILE *h = fopen(MINE "film.txt", "r"); mv.shape = 0; mv.turn = 1; if (h) { if (fscanf(h, "%d", &mv.turn) != 1) mv.turn = 1; fclose(h); } }
   mv.shape &= 3; mv.turn &= 3;
   if (!ff_ready() || !(lib = dlopen("libffplayer.so", RTLD_NOW | RTLD_GLOBAL))) { fprintf(stderr, "[media] no player: %s\n", dlerror()); wait_say("The console's film player is missing."); usleep(2000000); return 1; }
#define X(r, n, a) if (!(fp.n = (r (*) a)dlsym(lib, #n))) { fprintf(stderr, "[media] player lacks %s\n", #n); return 1; }
   FP(X)
#undef X
   subs_load(path); dis_fd = open("/dev/dis", O_RDWR); q = msgget(IPC_PRIVATE, 0666 | IPC_CREAT); memset(&vi, 0, sizeof(vi)); memset(&in, 0, sizeof(in));
   in.a.uri = (char *)path; in.a.msg_id = q; in.a.sync_type = HCPLAYER_AUDIO_MASTER; in.a.rotate_enable = true; in.a.rotate_type = (mv.turn + 2 * turned) & 3; in.a.start_time = from > 5 ? from * 1000 : 0;
   { pthread_t g; alive_at = now_ms(); guard_on = 1; if (!pthread_create(&g, NULL, guard, NULL)) pthread_detach(g); }
   fp.hcplayer_init(LOG_WARNING); p = fp.hcplayer_create(&in.a); fprintf(stderr, "[media] player %s, from %.0f s, turn %d\n", p ? "made" : "REFUSED", from, mv.turn);
   if (!p) { guard_on = 0; wait_say("This film cannot be played."); usleep(2000000); msgctl(q, IPC_RMID, NULL); return 3; }
   fp.hcplayer_play(p); t0 = told = saved = now_ms();
   while (!stop && !over)
   {
      uint32_t t = alive_at = now_ms(), k = upkeep(keys(LEFT | RIGHT), mv.held); HCPlayerMsg m; const char *sub = NULL; int show;
      while (msgrcv(q, &m, sizeof(m) - sizeof(long), 0, IPC_NOWAIT) > 0)
      {
         if (m.type != HCPLAYER_MSG_BUFFERING) fprintf(stderr, "[media] %u ms: player says %ld (%d)\n", t - t0, m.type, m.val);
         if (m.type == HCPLAYER_MSG_OPEN_FILE_FAILED || m.type == HCPLAYER_MSG_UNSUPPORT_FORMAT || m.type == HCPLAYER_MSG_ERR_UNDEFINED) { why = "This film cannot be played."; over = 1; }
         if (m.type == HCPLAYER_MSG_UNSUPPORT_ALL_VIDEO) { bad |= 1; why = "The console cannot show this kind of video."; } if (m.type == HCPLAYER_MSG_UNSUPPORT_ALL_AUDIO) { bad |= 2; mv.say = "The console cannot play this film's sound."; say_at = t; told = t; }
         if (m.type == HCPLAYER_MSG_STATE_EOS) { over = 1; done = 1; }
         if (m.type == HCPLAYER_MSG_STATE_READY || m.type == HCPLAYER_MSG_STATE_PLAYING || m.type == HCPLAYER_MSG_FIRST_VIDEO_FRAME_DECODED || m.type == HCPLAYER_MSG_FIRST_VIDEO_FRAME_SHOWED) { if (!ready) { ready = 1; mv.len = fp.hcplayer_get_duration(p) / 1000.; mv.tracks = fp.hcplayer_get_audio_streams_count(p); } if (!vi.width && !fp.hcplayer_get_cur_video_stream_info(p, &vi) && vi.width) { movie_shape(p, &vi); shape_at = t; } shown |= m.type == HCPLAYER_MSG_FIRST_VIDEO_FRAME_SHOWED; told = t; }
      }
      if (!glass.on && shape_at && (shown || t - shape_at > 1500)) { fprintf(stderr, "[media] film uncovered after %u ms, first picture %s\n", t - t0, shown ? "there" : "not reported"); glass.on = glass_open(); if (!glass.on) ioctl(fb.fd, FBIOBLANK, 1); told = t; }      /* not before there is a picture under it */
      if (bad & 1) over = 1;
      if (!glass.on) { if (!ready && t - t0 > 20000) { why = "This film did not start."; over = 1; } if (k & BTN_B) over = 1; usleep(15000); continue; }
      if (t - drawn > 200 || k) { mv.pos = asked >= 0 ? asked : fp.hcplayer_get_position(p) / 1000.; if (mv.pos < 0) mv.pos = 0; }
      if (k) told = t;
      if (k & BTN_B) break;
      if (k & (BTN_A | START)) { mv.held = !mv.held; if (mv.held) fp.hcplayer_pause(p); else fp.hcplayer_resume(p); }
      if (k & BTN_Y) { mv.shape = (mv.shape + 1) & 3; movie_shape(p, &vi); { static char s[60]; snprintf(s, sizeof(s), T("Shape: %s"), T(shapes[mv.shape])); mv.say = s; } say_at = t; }
      if (k & BTN_X) { char b[8]; mv.turn = (mv.turn + 1) & 3; i = fp.hcplayer_change_rotate_type(p, (mv.turn + 2 * turned) & 3); fprintf(stderr, "[media] turn %d: %d\n", mv.turn, i); movie_shape(p, &vi); snprintf(b, sizeof(b), "%d\n", mv.turn); save_file("film.txt", b); mv.say = "Picture turned. This is kept for all films."; say_at = t; }
      if (k & SELECT && mv.tracks > 1) { static char s[80]; mv.track = (mv.track + 1) % mv.tracks; fp.hcplayer_change_audio_track(p, mv.track); snprintf(s, sizeof(s), T("Sound track %d of %d"), mv.track + 1, mv.tracks); mv.say = s; say_at = t; }
      if (k & (LEFT | RIGHT | L1 | R1)) { double by = k & (LEFT | RIGHT) ? 10 : 60; asked = mv.pos + (k & (LEFT | L1) ? -by : by); if (asked < 0) asked = 0; if (mv.len > 3 && asked > mv.len - 3) asked = mv.len - 3; mv.pos = asked; jump_at = t; }
      if (asked >= 0 && jump_at && t - jump_at > 300 && !(key_held & (LEFT | RIGHT))) { i = fp.hcplayer_seek(p, (int64_t)(asked * 1000)); fprintf(stderr, "[media] to %.0f s: %d\n", asked, i); jump_at = 0; mv.held = 0; saved = t; }
      if (asked >= 0 && !jump_at && t - saved > 700) asked = -1;
      if (mv.say && t - say_at > 3500) mv.say = NULL;
      for (i = 0; i < nsubs; i++) if (mv.pos >= subs[i].from && mv.pos <= subs[i].to) { sub = subs[i].s; break; }
      mv.sub = sub; show = mv.held || asked >= 0 || mv.say || t - told < 3500;
      if (show ? (t - drawn > 250 || k || last_bar != 1) : last_bar != 0) { glass_put(show ? movie_bar : NULL, H - 78, H); drawn = t; last_bar = show; }
      if (sub != last_sub) { glass_put(sub ? movie_sub : NULL, H - 92 - 84, H - 84); last_sub = sub; }
      if (t - saved > 60000 && !mv.held && mv.pos > 30) { saved = t; snprintf(extra, sizeof(extra), "%d,%d", mv.shape, mv.turn); place_set(path, mv.pos, extra); }
      usleep(20000);
   }
   mv.pos = asked >= 0 ? asked : fp.hcplayer_get_position(p) / 1000.; if (glass.on) glass_shut(); fp.hcplayer_stop2(p, true, true); guard_on = 0; msgctl(q, IPC_RMID, NULL); if (dis_fd >= 0) close(dis_fd);
   if (vi.width) { snprintf(extra, sizeof(extra), "%d,%d", mv.shape, mv.turn); if (done || (mv.len > 60 && mv.pos > mv.len * .97)) place_set(path, -1, NULL); else if (mv.pos > 30) place_set(path, mv.pos, extra); }
   free(fade_old); fade_old = NULL; if (glass.on) { if (!glass_close()) return 1; } else ioctl(fb.fd, FBIOBLANK, FB_BLANK_UNBLANK);
   if (why) { fprintf(stderr, "[media] %s\n", why); set_light(1); wait_say(why); usleep(2500000); code = 0; }
   return code;
}
