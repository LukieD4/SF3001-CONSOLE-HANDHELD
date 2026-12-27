/* player.c : "media player": decodes songs into the shared memory of sf3000_music.h and has no screen and no sound device of its own.
 * It is started by the music page and stays when that closes. Ends when told to, or after a quarter of an hour of pause. */
static int *order_; static int spot;
static void order_make(int shuffle, int keep)
{
   int i, n = list.n; free(order_); if (!(order_ = malloc((n + 1) * sizeof(int)))) exit(1); for (i = 0; i < n; i++) order_[i] = i; spot = keep;
   if (shuffle) { for (i = n - 1; i > 0; i--) { int j = (int)(rand() / (RAND_MAX + 1.) * (i + 1)), t = order_[i]; order_[i] = order_[j]; order_[j] = t; } for (i = 0; i < n; i++) if (order_[i] == keep) { order_[i] = order_[0]; order_[0] = keep; } spot = 0; }
}
static struct { dec_t d; conv_t c; int open, rate, pend, heard_spot; uint32_t mark; float from; char title[300]; } pl;
static int pl_song(const char *path)      /* opens a song; what is still in the store of the one before is heard first */
{
   char b[300]; if (pl.open) dec_close(&pl.d); pl.open = 0; if (!dec_open(&pl.d, path)) { fprintf(stderr, "[player] cannot play %s\n", path); return 0; }
   pl.open = 1; pl.rate = pl.d.rate; conv_open(&pl.c, pl.rate); pl.mark = mus->in; pl.from = 0; pl.pend = 1; snprintf(pl.title, sizeof(pl.title), "%s", *pl.d.title ? pl.d.title : title_of(path, b, sizeof(b)));
   fprintf(stderr, "[player] %s: %d Hz, %.1f s, kind %d\n", base_name(path), pl.d.rate, pl.d.length, pl.d.kind); return 1;
}
static void pl_tell(void)      /* the song that is heard from now on */
{
   int fresh = strcmp(mus->path, list.f[order_[spot]].path); pl.pend = 0; pl.heard_spot = spot;
   mus->start = pl.mark; mus->from = pl.from; mus->length = (float)pl.d.length; mus->index = spot; mus->count = list.n;
   if (!fresh) { mus->song++; return; }
   snprintf(mus->path, sizeof(mus->path), "%s", list.f[order_[spot]].path); snprintf(mus->title, sizeof(mus->title), "%s", pl.title); snprintf(mus->artist, sizeof(mus->artist), "%s", pl.d.artist); snprintf(mus->album, sizeof(mus->album), "%s", pl.d.album);
   __sync_synchronize(); mus->song++;
   if (!mus->page && mus->on) { char a[90]; snprintf(a, sizeof(a), "%s", simple(mus->title)); tell("toast note|%s|%s", a, simple(mus->artist)); }
}
static void pl_flush(void) { mus->hold = 1; usleep(45000); mus->out = mus->in; }      /* whoever plays it fades out first */
static int pl_go(int to, double at, int step)      /* another song or another place, at once. Songs that cannot be played are passed over */
{
   int n; pl_flush(); if (step && to >= list.n) to = 0; if (to < 0) to = list.n - 1;
   for (n = 0; to != spot || !pl.open; n++) { spot = to; if (!(step && lock_keeps(list.f[order_[spot]].path)) && pl_song(list.f[order_[spot]].path)) break; if (n >= list.n || n > 40) { mus->failed = 1; return 0; } to = (to + (step < 0 ? list.n - 1 : 1)) % list.n; at = 0; }
   if (at > 0 || !n) { dec_seek(&pl.d, at); conv_open(&pl.c, pl.rate); }
   pl.from = (float)pl.d.at; pl.mark = mus->in; pl.pend = 1; return 1;
}
static float music_at(void) { float s = mus->from + (int32_t)(mus->out - mus->start) / 48000.f; return s < 0 ? 0 : s; }
static int player(const char *path)
{
   static int16_t b[4096][2]; int d, i, n, ended = 0, any = !strcmp(path, "*"), shuffled, first = 0; uint32_t quiet = 0; void *m; FILE *h; char l[64];
   if ((d = open(SF_MUSIC_FILE, O_RDWR | O_CREAT | O_CLOEXEC, 0666)) < 0 || ftruncate(d, sizeof(sf_music_t)) || (m = mmap(NULL, sizeof(sf_music_t), PROT_READ | PROT_WRITE, MAP_SHARED, d, 0)) == MAP_FAILED) { fprintf(stderr, "[player] no memory: %s\n", strerror(errno)); return 1; }
   close(d); mus = m; if (mus->magic == SF_MUSIC_MAGIC && sf_music_alive(mus)) return 0;      /* one is enough */
   mus->out = mus->in; mus->cmd = MC_NONE; mus->failed = 0; mus->hold = 1; mus->on = 1; mus->repeat = 0; mus->shuffle = shuffled = any; mus->game = 200; mus->volume = 100; mus->page = 1; *mus->path = 0;
   if ((h = fopen(MINE "settings.txt", "r"))) { while (fgets(l, sizeof(l), h)) if (!strncmp(l, "music=", 6)) mus->game = atoi(l + 6) == 0 ? 200 : atoi(l + 6) == 1 ? 100 : 0; fclose(h); }
   if ((h = fopen(MINE "music.txt", "r"))) { if (fscanf(h, "%d", &i) == 1 && i >= 0 && i <= 100) mus->volume = i; fclose(h); } mus->loud = sf_music_level(mus->volume, mus->game);
   art_off = 1; __sync_synchronize(); mus->pid = getpid(); mus->magic = SF_MUSIC_MAGIC; if (nice(4)) {}
   for (i = 0; i < list.n; i++) if (!strcmp(list.f[i].path, path)) first = i;
   srand((unsigned)time(NULL) ^ now_ms() * 7919u); order_make(any, any ? (int)(rand() / (RAND_MAX + 1.) * list.n) : first); d = spot; spot = -1; into = mus; if (!pl_go(d, 0, 1)) goto out;
   while (!stop)
   {
      int c = mus->cmd; uint32_t have, need;
      if (c)
      {
         double to = mus->cmd_to; mus->cmd = MC_NONE; if (c == MC_QUIT) break;
         if (pl.pend && c != MC_PLAY && c != MC_NEXT && pl.heard_spot != spot && mus->out != mus->in) { ended = 0; if (c == MC_BACK && music_at() > 4) c = MC_SEEK, to = 0; if (!pl_go(c == MC_BACK ? pl.heard_spot - 1 : pl.heard_spot, c == MC_SEEK ? to : 0, c == MC_BACK ? -1 : 0)) break; continue; }      /* the next song was already being read */
         if (c == MC_PLAY)
         {
            any = to > .5f; for (i = 0; i < list.n; i++) free(list.f[i].path); free(list.f); files_of(&list, kind_find("music")); lock_sift(&list); if (!list.n) { mus->failed = 1; break; }
            for (first = i = 0; i < list.n; i++) if (!strcmp(list.f[i].path, mus->ask)) first = i;
            order_make(any, any ? (int)(rand() / (RAND_MAX + 1.) * list.n) : first); mus->shuffle = shuffled = any; d = spot; spot = -1; if (!pl_go(d, 0, 1)) break; mus->on = 1;
         }
         else if (c == MC_NEXT) { if (!pl_go(pl.pend && pl.heard_spot != spot ? spot : spot + 1, 0, 1)) break; }
         else if (c == MC_BACK) { if (!pl_go(music_at() > 4 ? spot : spot - 1, 0, -1)) break; }
         else if (c == MC_SEEK && !pl_go(spot, to, 0)) break;
         ended = 0; continue;
      }
      if (pl.pend && (int32_t)(mus->out - pl.mark) >= 0 && (mus->in != pl.mark || ended)) pl_tell();
      if (shuffled != mus->shuffle && !pl.pend) { shuffled = mus->shuffle; order_make(shuffled, order_[spot]); pl.heard_spot = mus->index = spot; }
      if (mus->on || (mus->page && !mus->failed)) quiet = 0; else if (!quiet) quiet = now_ms() | 1; else if (now_ms() - quiet > 900000) break;
      have = mus->in - mus->out;
      if (ended)
      {
         if (pl.pend) { usleep(20000); continue; }      /* a song shorter than the store */
         if (mus->repeat == 2) { pl.mark = mus->in; pl.from = 0; dec_seek(&pl.d, 0); conv_open(&pl.c, pl.rate); pl.pend = 1; ended = 0; }
         else if (mus->repeat == 1 || spot + 1 < list.n)
         {
            for (i = 0; i < list.n && i < 40; i++) { spot = (spot + 1) % list.n; if (!lock_keeps(list.f[order_[spot]].path) && pl_song(list.f[order_[spot]].path)) break; } if (!pl.open) { mus->failed = 1; break; } ended = 0;
         }
         else if (!have) { usleep(300000); mus->on = 0; if (!pl_go(0, 0, 1)) break; ended = 0; }      /* the end: ready to begin again */
         else usleep(30000);
         continue;
      }
      need = (uint32_t)(4096 * 48000.f / pl.rate) + 2048; if (need < 24000) need = 24000;      /* half a second at a time, so that it is seldom awake */
      if (have + need > SF_MUSIC_RING - SF_MUSIC_KEEP) { usleep(mus->on ? 40000 : 100000); continue; }
      n = dec_read(&pl.d, b, 4096); if (!n) { ended = 1; mus->hold = 0; continue; }
      if (pl.d.rate != pl.rate) { pl.rate = pl.d.rate; conv_open(&pl.c, pl.rate); }      /* some AAC files only tell their real rate now */
      conv_put(&pl.c, (const int16_t (*)[2])b, n);
      if (mus->hold && mus->in - mus->out > 9600) mus->hold = 0;
   }
out:
   mus->hold = 1; __sync_synchronize(); mus->pid = 0; fprintf(stderr, "[player] ends, failed %d\n", mus->failed); return 0;
}
/* starts it as a program of its own, with nobody waiting for it */
static int player_start(const char *path)
{
   uint32_t t = now_ms(); int s; pid_t p; if (mus) { mus->failed = 0; *mus->path = 0; } if ((p = fork()) < 0) return 0;
   if (!p) { int i; if (fork()) _exit(0); setsid(); for (i = 3; i < 256; i++) close(i); signal(SIGINT, SIG_IGN); execl(MINE "media", "media", "player", path, (char *)NULL); execl("/proc/self/exe", "media", "player", path, (char *)NULL); _exit(1); }
   while (waitpid(p, &s, 0) < 0 && errno == EINTR) {}
   while (!stop && now_ms() - t < 8000) { usleep(20000); if (!mus) mus = sf_music_map(1); if (mus && mus->failed && !mus->pid) return 0; if (sf_music_alive(mus) && *mus->path && mus->in - mus->out > 4800) return 1; }
   return 0;
}
