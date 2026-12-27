/* music.c : the music page: shows what the player (player.c) is doing and gives it orders. Closing the page leaves the music on */
#define BARS 28
static void bars_of_sound(float *now)      /* how strong each pitch range is in what the speaker plays at this moment */
{
   static float re[1024], im[1024], win[1024], c_[512], s_[512]; static int made; int i, j, k, l; unsigned at = mus->out - 110 * 48 - 1024;
   if (!made) { made = 1; for (i = 0; i < 1024; i++) win[i] = .5f - .5f * cosf(2 * (float)M_PI * i / 1024); for (i = 0; i < 512; i++) { c_[i] = cosf(2 * (float)M_PI * i / 1024); s_[i] = -sinf(2 * (float)M_PI * i / 1024); } }
   for (i = 0; i < 1024; i++) { const int16_t *s = mus->s[(at + i) & (SF_MUSIC_RING - 1)]; for (j = 0, k = i, l = 0; l < 10; l++, k >>= 1) j = j << 1 | (k & 1); re[j] = (s[0] + s[1]) * win[i] / 65536; im[j] = 0; }
   for (l = 1; l < 1024; l <<= 1) for (j = 0; j < l; j++) { float wr = c_[j * (512 / l)], wi = s_[j * (512 / l)]; for (i = j; i < 1024; i += l * 2) { float xr = re[i + l] * wr - im[i + l] * wi, xi = re[i + l] * wi + im[i + l] * wr; re[i + l] = re[i] - xr; im[i + l] = im[i] - xi; re[i] += xr; im[i] += xi; } }
   for (i = 0; i < BARS; i++)
   {
      float a = 1.2f * powf(1.225f, (float)i), b = a * 1.225f, m = 0, v; int f = (int)a, t = (int)b + 1; if (t > 500) t = 500; for (k = f; k < t; k++) { float p = re[k] * re[k] + im[k] * im[k]; if (p > m) m = p; }
      v = !mus->on ? 0 : clampf((10 * log10f(m + 1e-6f) + 14 + i * .5f) / 46, 0, 1); now[i] = v > now[i] ? now[i] + (v - now[i]) * .7f : now[i] * .86f;
   }
}
static void cover_find(const char *path, pic_t *art)      /* "Song.jpg" next to "Song.mp3" (small, made by the PC app), then the one inside the song, then the one of its folder */
{
   static dec_t d; static const char *const n[] = { "cover.jpg", "folder.jpg", "Cover.jpg", "Folder.jpg", "cover.png", "front.jpg", "AlbumArt.jpg" }; char p[900]; unsigned i; const char *s = strrchr(path, '/'), *e = strrchr(path, '.'); pic_free(art);
   if (s && e > s) { snprintf(p, sizeof(p), "%.*s.jpg", (int)(e - path), path); if (!access(p, R_OK) && pic_open(art, p, 90000, 0)) return; }
   if (dec_open(&d, path)) { *art = d.art; memset(&d.art, 0, sizeof(d.art)); dec_close(&d); }
   for (i = 0; s && i < sizeof(n) / sizeof(*n) && !art->px; i++) { snprintf(p, sizeof(p), "%.*s/%s", (int)(s - path), path, n[i]); if (!access(p, R_OK)) pic_open(art, p, 90000, 0); }
}
static void music_ask(int cmd, float to) { mus->cmd_to = to; __sync_synchronize(); mus->cmd = cmd; }
static int music(const char *path)      /* a song, "*" = all in any order, "=" = whatever is playing */
{
   int asleep = 0, i, fresh = 1, code = 0; float tall[BARS] = { 0 }; uint16_t *still = malloc(W * H * 2); uint32_t drawn = 0, song = 0, want_at = 0, gone = 0; char c1[24], c2[24], l[120]; double want = -1; static pic_t art; static char shown[900]; if (!still) return 1;
   if (!music_there()) { wait_say("One moment..."); if (!player_start(!strcmp(path, "=") ? "*" : path)) { wait_say("This music cannot be played."); usleep(1800000); free(still); return 3; } }
   else if (strcmp(path, "="))
   {
      if (!strcmp(path, "*") || strcmp(path, mus->path)) { uint32_t t = now_ms(), was = mus->song; snprintf(mus->ask, sizeof(mus->ask), "%s", path); music_ask(MC_PLAY, !strcmp(path, "*")); while (!stop && mus->song == was && mus->pid && now_ms() - t < 5000) usleep(10000); }
      else mus->on = 1;
   }
   mus->page = 1; key_held = 0xffff;
   while (!stop)
   {
      uint32_t t = now_ms(), k = keys(LEFT | RIGHT); double pos, len; int quiet;
      if (!sf_music_alive(mus)) { if (!gone) gone = t; if (t - gone > 300) { code = mus->failed ? 3 : 0; break; } } else gone = 0;
      if (asleep)
      {
         if (asleep == 1) { if (!key_held) asleep = 2; }      /* the button that did this must be let go first */
         else if (k) { asleep = 0; idle_at = t; ioctl(fb.fd, FBIOBLANK, FB_BLANK_UNBLANK); tell("sleep 0"); fresh = 1; }
         if (asleep) { upkeep(0, 0); usleep(40000); } continue;
      }
      k = upkeep(k, 1);
      if (k & BTN_B) break;
      if (k & (BTN_A | START)) { mus->on = !mus->on; fresh = 1; }
      if (k & BTN_Y) { mus->shuffle = !mus->shuffle; fresh = 1; } if (k & BTN_X) { mus->repeat = (mus->repeat + 1) % 3; fresh = 1; }
      if (k & SELECT || (!film_ms && (int32_t)(t - idle_at) > 240000 && mus->on)) { asleep = 1; if (dimmed) { dimmed = 0; tell("dim 0"); } tell("sleep 1"); ioctl(fb.fd, FBIOBLANK, 1); continue; }
      len = mus->length; pos = want >= 0 ? want : mus->from + (int32_t)(mus->out - mus->start) / 48000. - .11; if (pos < 0) pos = 0; if (len > 0 && pos > len) pos = len;
      if (k & (LEFT | RIGHT)) { want = pos + (k & LEFT ? -5 : 5); if (len > 0 && want > len - 1) want = len - 1; if (want < 0) want = 0; want_at = t; pos = want; }
      if (want >= 0 && t - want_at > 260 && !(key_held & (LEFT | RIGHT)) && !mus->cmd) { music_ask(MC_SEEK, (float)want); pos = want; want = -2; want_at = mus->song; }
      if (want == -2) { if (mus->song != want_at) want = -1; else { usleep(5000); continue; } }      /* until the player is there */
      if (k & R1) { music_ask(MC_NEXT, 0); play(SND_MOVE); } if (k & L1) { music_ask(MC_BACK, 0); play(SND_MOVE); }
      if (song != mus->song) { song = mus->song; fresh = 1; if (strcmp(shown, mus->path)) { snprintf(shown, sizeof(shown), "%s", mus->path); cover_find(shown, &art); } }
      quiet = osd.low || dimmed; if (!fresh && t - drawn < (quiet || !mus->on ? 480u : 45u) && !k) { usleep(12000); continue; }
      if (fresh)
      {
         int ax = 48, ay = 84, as = 270, tx = 356; fresh = 0; scene_put(); { char n[40]; snprintf(n, sizeof(n), T("%d of %d"), mus->index + 1, mus->count); heading(ICON_NOTE, "Music", n); }
         if (art.px) pic_cover(&art, ax, ay, as, as, 1); else { fill(ax, ay, as, as, 18, .22f, WHITE_INK); stamp(HALO, ax + as / 2 - 90, ay + as / 2 - 90, .35f); stamp(ICON_NOTE, ax + as / 2 - 36, ay + as / 2 - 36, .9f); }
         text_raw++; text(FONT_BIG, mus->title, tx, 84, 1, W - tx - 40); text(FONT_MID, mus->artist, tx, 124, .85f, W - tx - 40); text(FONT_SMALL, mus->album, tx, 156, .65f, W - tx - 40); text_raw--;
         help("A  Pause    L1 / R1  Song    Left / Right  Time    Y  Shuffle    X  Repeat    Select  Screen off    B  Back");
         memcpy(still, fb.px, W * H * 2);
      }
      else memcpy(fb.px, still, W * H * 2);
      drawn = t; corner(1); if (!quiet) bars_of_sound(tall);
      for (i = 0; i < BARS; i++) { int h = quiet ? 3 : 3 + (int)(96 * tall[i]); fill(356 + i * 16, 296 - h, 11, h, 2, .85f, WHITE_INK); }
      clocked(pos, c1); clocked(len, c2); if (len > 0) { bar(356, 322, 448, pos / len); text(FONT_SMALL, c2, 804 - width(FONT_SMALL, c2), 340, .8f, 0); } text(FONT_SMALL, c1, 356, 340, .8f, 0);
      snprintf(l, sizeof(l), "%s%s%s%s%s", !mus->on ? T("Paused") : "", mus->shuffle ? "   " : "", mus->shuffle ? T("Shuffle") : "", mus->repeat ? "   " : "", mus->repeat == 1 ? T("Repeat all") : mus->repeat == 2 ? T("Repeat this") : ""); text(FONT_SMALL, trim(l), 356 + (448 - width(FONT_SMALL, trim(l))) / 2, 340, .8f, 0);
      screen_show();
   }
   mus->page = 0; if (asleep) { ioctl(fb.fd, FBIOBLANK, FB_BLANK_UNBLANK); tell("sleep 0"); }
   if (!code) play(SND_BACK); if (mus->on && !mus->told && sf_music_alive(mus)) { mus->told = 1; tell("toast note|The music plays on|L1 + Volume: other song   R1 + Volume: pause, stop"); }
   pic_free(&art); *shown = 0; free(still); return code;
}
