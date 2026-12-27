/* front : the SF3001 start-up and menu. Our own code and artwork.
 *   front [boot] [failed]     boot = play the start-up, failed = say that the last game did not start
 *   front media [failed]      back from the media program: go to where it was started
 *   front off                 say that the console did not restart
 *   front stock               Select was held: to the original menu, after the passcode if there is one
 * Leaves with 10 = start what /tmp/front_run says (emulator, then game), 11 = open RetroArch, 12 = original menu, 13 = restart, 14 = start the media program with /tmp/front_run (kind, then file), 15 = back to the game that is set aside (/tmp/parked, see start.sh).
 * The panel is on its side: picture (x, y) is at frame[x * 480 + 479 - y], so everything is drawn column by column. */
#include "ui.h"
#include <sys/resource.h>
#include <sys/syscall.h>
#include "lists.h"
#include "lock.h"
#include "../build_number.h"
#define TEXT_(x) #x
#define TEXT_OF(x) TEXT_(x)
__attribute__((used)) static const char build_mark[] = "SF3001-BUILD:" TEXT_OF(BUILD) ":";      /* read by the PC app and by release/package.py */
static void save_file(const char *name, const char *data);
static void clock_save(int exact) { char b[40]; if (!clock_known()) return; snprintf(b, sizeof(b), "%ld %d\n", (long)time(NULL), exact); save_file("clock.txt", b); }
static void clock_begin(void)
{
   long at = 0; int exact = 0; FILE *h; struct timespec up;
   if (!clock_known() && (h = fopen(MINE "clock.txt", "r")))
   {
      if (fscanf(h, "%ld %d", &at, &exact) >= 1 && at > SET_TIME) { struct timeval v = { 0, 0 }; clock_gettime(CLOCK_MONOTONIC, &up); v.tv_sec = at + up.tv_sec; settimeofday(&v, NULL); if (exact) { int d = open("/tmp/clock_ok", O_WRONLY | O_CREAT, 0666); if (d >= 0) close(d); } }
      fclose(h);
      if (exact) clock_save(0);      /* only good for one restart */
   }
   clock_guess = access("/tmp/clock_ok", F_OK) != 0; fprintf(stderr, "[front] build %d, clock %ld, %s\n", BUILD, (long)time(NULL), !clock_known() ? "not set" : clock_guess ? "estimated" : "set");
}
static int month_days(int m, int y) { return m == 2 ? 28 + ((y % 4 == 0 && y % 100) || y % 400 == 0) : 30 + ((m + (m > 7)) & 1); }

/* ---- time played, by game */
static struct { long s; char *path; } *played; static int nplayed;
static long played_for(const char *path) { int i; for (i = 0; i < nplayed; i++) if (!strcmp(played[i].path, path)) return played[i].s; return 0; }
static void played_add(const char *path, long s)
{
   int i; void *n; for (i = 0; i < nplayed; i++) if (!strcmp(played[i].path, path)) { played[i].s += s; return; }
   if (nplayed >= 1000 || !(n = realloc(played, (nplayed + 1) * sizeof(*played)))) return;
   played = n; played[nplayed].s = s; played[nplayed++].path = strdup(path);
}
static void played_begin(void)      /* start.sh notes the time of the running game every minute, so that switching off in a game loses little */
{
   char l[900], *p; FILE *h; long s; if ((h = fopen(MINE "played.txt", "r"))) { while (fgets(l, sizeof(l), h)) { l[strcspn(l, "\r\n")] = 0; if ((p = strchr(l, '\t')) && (s = atol(l)) > 0) played_add(p + 1, s); } fclose(h); }
   if (!(h = fopen(MINE "session.txt", "r"))) return;
   l[0] = 0; s = fgets(l, sizeof(l), h) ? atol(l) : 0; l[0] = 0; if (fgets(l, sizeof(l), h)) l[strcspn(l, "\r\n")] = 0; fclose(h);
   if (s >= 20 && s < 360000 && *l) { char *b; int i; size_t k = 0, room = 16; played_add(l, s); for (i = 0; i < nplayed; i++) room += strlen(played[i].path) + 16; if ((b = malloc(room))) { *b = 0; for (i = 0; i < nplayed; i++) k += sprintf(b + k, "%ld\t%s\n", played[i].s, played[i].path); save_file("played.txt", b); free(b); } }
   unlink(MINE "session.txt");
}

/* ---- what is in the menu */
typedef struct { char *title, *note, *path; int icon, act, sys, lock, veil, own /* its icon without the padlock */; } item_t;
typedef struct { char name[32]; int icon, count, room, sel, hid; float at; item_t *it; } col_t;
enum { PLAY, THEME, SOUND, INTRO, ABOUT, RETRO, STOCK, DETAIL, REC, RECSND, RESUME, PSX, NAP, OFF, LIGHT, LOWP, CLOCK, CHECK, LUCKY, MEDIA, TOUR, GUARD, PAGE, LANG, ACHIEVE, ORIENT };
enum { NONE, E_LIGHT, E_CLOCK, E_CHECK };
static struct { char name[32], core[64], ext[96], dirs[96]; int icon; } sys[24]; static int systems;
static col_t cols[32]; static int ncols, cur; static col_t *recent, *favs; static float cur_at; static int first_sys;
static item_t *add(col_t *c, const char *title, const char *note, const char *path, int icon, int act, int s)
{
   item_t *i; if (c->count == c->room) { item_t *n = realloc(c->it, (c->room = c->room ? c->room * 2 : 16) * sizeof(item_t)); if (!n) exit(1); c->it = n; }
   i = &c->it[c->count++]; i->title = strdup(title); i->note = strdup(note ? note : ""); i->path = path ? strdup(path) : NULL; i->icon = i->own = icon; i->act = act; i->sys = s; i->lock = i->veil = 0; return i;
}
static col_t *column(const char *name, int icon) { col_t *c = &cols[ncols++]; memset(c, 0, sizeof(*c)); snprintf(c->name, sizeof(c->name), "%s", name); c->icon = icon; return c; }
/* every game, also the hidden ones, for the Parental controls (guard.h) */
typedef struct { char *path, *title; int sys; } every_t; static every_t *every; static int nevery, every_room, hidden;
static void every_add(const char *path, const char *title, int s) { if (!lk.on) return; if (nevery == every_room) { void *q = realloc(every, (every_room = every_room ? every_room * 2 : 128) * sizeof(every_t)); if (!q) return; every = q; } every[nevery].path = strdup(path); every[nevery].title = strdup(title); every[nevery++].sys = s; }
static int ext_rank(const char *file, const char *exts)      /* 1 = best, 0 = not a game */
{
   const char *dot = strrchr(file, '.'), *p = exts; int n = 1; size_t len; if (!dot || !(len = strlen(++dot))) return 0;
   while (*p) { size_t k = strcspn(p, " "); if (k == len && !strncasecmp(p, dot, k)) return n; p += k; p += strspn(p, " "); n++; }
   return 0;
}
static void add_game(col_t *c, const char *path, int s)      /* "Name (Europe) (En,Fr).iso": name, and the rest as a note */
{
   char name[256], note[256] = "", *p, *q = note; const char *f = strrchr(path, '/'); snprintf(name, sizeof(name), "%s", f ? f + 1 : path);
   char disc[24] = "";
   if ((p = strrchr(name, '.'))) *p = 0;
   if ((p = strcasestr(name, "(disc ")) && strlen(p) < 200) { size_t k = strcspn(p, ")"); if (k < 20 && p[k]) { snprintf(disc, sizeof(disc), ", %.*s", (int)k - 1, p + 1); memmove(p, p + k + 1, strlen(p + k + 1) + 1); } }
   if ((p = strpbrk(name + (*name != 0), "(["))) { char *r = p; for (; *r; r++) if (*r == '(' || *r == '[') { if (q > note) q += sprintf(q, "  -  "); } else if (*r != ')' && *r != ']' && !(*r == ' ' && (r[1] == '(' || r[1] == '[' || !r[1])) && q < note + sizeof(note) - 8) *q++ = *r; *q = 0; *p = 0; }
   { long s = played_for(path); if (s >= 60) { char w[256]; snprintf(w, sizeof(w), "%s", note); size_t z = snprintf(note, sizeof(note), T("%s played"), long_time(s)); snprintf(note + z, sizeof(note) - z, "%s%.200s", *w ? "  -  " : "", w); } }
   { char full[290]; snprintf(full, sizeof(full), "%s%s", trim(name), disc); add(c, full, note, path, 0, PLAY, s); }
}
static void scan(col_t *c, const char *dir, int s, int deep)
{
   DIR *d = opendir(dir); struct dirent *e; if (!d) return;
   while (!stop && (e = readdir(d)))
   {
      char p[768]; int r; struct stat st; if (*e->d_name == '.') continue;
      snprintf(p, sizeof(p), "%s/%s", dir, e->d_name);
      if ((r = ext_rank(e->d_name, sys[s].ext)))
      {
         const char *dot = strrchr(e->d_name, '.');
         if (!strcasecmp(dot, ".bin") && (strcasestr(e->d_name, "(track") || stat(p, &st) || st.st_size < 8 << 20)) continue;      /* a disc's other tracks, or another console's game */
         add_game(c, p, s);
      }
      else if (deep && e->d_type != DT_REG && !stat(p, &st) && S_ISDIR(st.st_mode)) scan(c, p, s, deep - 1);
   }
   closedir(d);
}
static int stem_len(const char *p) { const char *d = strrchr(p, '.'); return d ? (int)(d - p) : (int)strlen(p); }
static const char *sort_ext;
static int by_name(const void *a, const void *b)
{
   const item_t *x = a, *y = b; int r = strcasecmp(x->title, y->title), i = stem_len(x->path), j = stem_len(y->path); if (r) return r;
   if ((r = strncmp(x->path, y->path, i < j ? i : j)) || (r = i - j)) return r;
   return ext_rank(x->path, sort_ext) - ext_rank(y->path, sort_ext);
}
static void games(int s)
{
   char core[160], dirs[96], *p, *save; int i, n; col_t *c;
   snprintf(core, sizeof(core), HOME "cores/%s", sys[s].core); if (access(core, R_OK) || ncols > 28) return;
   c = column(sys[s].name, sys[s].icon); snprintf(dirs, sizeof(dirs), "%s", sys[s].dirs);
   for (p = strtok_r(dirs, " ", &save); p; p = strtok_r(NULL, " ", &save)) { char d[128]; snprintf(d, sizeof(d), CARD "%s", p); scan(c, d, s, 1); }
   if (!c->count) { free(c->it); ncols--; return; }
   sort_ext = sys[s].ext; qsort(c->it, c->count, sizeof(item_t), by_name);
   for (i = 1, n = 1; i < c->count; i++)      /* the same game as .cue and .bin: keep the better one */
   { item_t *a = &c->it[n - 1], *b = &c->it[i]; int k = stem_len(b->path); if (stem_len(a->path) == k && !strncmp(a->path, b->path, k)) continue; c->it[n++] = *b; }
   c->count = n;
   for (i = n = 0; i < c->count; i++)
   {
      item_t *a = &c->it[i]; int v; every_add(a->path, a->title, s); if (age) { v = age_game(a->path, sys[s].name); if (age_hides(a->path, v)) { free(a->title); free(a->note); free(a->path); hidden++; continue; } a->lock = age_over(v) && fine_find(a->path) < 0 ? v : 0; } c->it[n++] = *a;
   }
   if (!(c->count = n)) { free(c->it); ncols--; }
}
static void read_systems(void)
{
   char l[512], *f[5], *p; int n; FILE *h = fopen(MINE "systems.txt", "r"); unsigned k; if (!h) return;
   while (systems < 24 && fgets(l, sizeof(l), h))
   {
      if (*l == '#') continue;
      for (n = 0, p = l; n < 5 && p; n++) { f[n] = p; if ((p = strchr(p, '|'))) *p++ = 0; }
      if (n < 5) continue;
      snprintf(sys[systems].name, 32, "%s", trim(f[0])); snprintf(sys[systems].core, 64, "%s", trim(f[2])); snprintf(sys[systems].ext, 96, "%s", trim(f[3])); snprintf(sys[systems].dirs, 96, "%s", trim(f[4])); sys[systems].icon = ICON_PAD;
      for (k = 0; k < sizeof(icon_names) / sizeof(*icon_names); k++) if (!strcmp(icon_names[k].name, trim(f[1]))) sys[systems].icon = icon_names[k].icon;
      systems++;
   }
   fclose(h);
}
static void music_loud(void) { if (mus) { mus->game = 200; mus->loud = sf_music_level(mus->volume, mus->game); } }
static void save_settings(void) { char b[200]; snprintf(b, sizeof(b), "lang=%s\ntheme=%s\nsound=%d\nintro=%d\nfast=%d\nresume=%d\npsx=%d\nrec=%d\nrecsnd=%d\nlight=%d\nlow=%d\nachieve=%d\nturn=%d\n", lang_code(), themes[set_theme].name, set_sound, set_intro, set_fast, set_resume, set_psx, set_rec, set_recsnd, set_level, set_low, set_achieve, turned ? 180 : 0); save_file("settings.txt", b); }
static void turn_tell(void) { FILE *h = fopen(TURNED, "w"); if (h) { fputs(turned ? "1\n" : "0\n", h); fclose(h); } tell("turn %d", turned); }      /* for music, films and books, RetroArch (sf3000_gfx.c, sf3000_joypad.c) and the message service */
static void load_settings(void)
{
   char l[96]; int k; FILE *h = fopen(MINE "settings.txt", "r"); if (!h) return;
   while (fgets(l, sizeof(l), h)) { trim(l); l[strcspn(l, "\r\n")] = 0; if (!strncmp(l, "lang=", 5)) lang_use(lang_find(l + 5)); if (!strncmp(l, "sound=", 6)) set_sound = l[6] != '0'; if (!strncmp(l, "intro=", 6)) set_intro = l[6] != '0'; if (!strncmp(l, "fast=", 5)) set_fast = l[5] == '1'; if (!strncmp(l, "rec=", 4)) set_rec = l[4] == '0' ? 0 : l[4] == '2' ? 2 : 1; if (!strncmp(l, "recsnd=", 7)) set_recsnd = l[7] == '1'; if (!strncmp(l, "resume=", 7)) set_resume = l[7] == '1'; if (!strncmp(l, "psx=", 4)) set_psx = l[4] == '1'; if (!strncmp(l, "achieve=", 8)) set_achieve = l[8] != '0'; if (!strncmp(l, "turn=", 5)) turned = atoi(l + 5) == 180; if (!strncmp(l, "light=", 6)) { set_level = atoi(l + 6); if (set_level > 100 || set_level < 5) set_level = -1; } if (!strncmp(l, "low=", 4)) set_low = l[4] == '1' ? 1 : l[4] == '2' ? 2 : 0; if (!strncmp(l, "theme=", 6)) for (k = 0; k < THEMES; k++) if (!strcmp(l + 6, themes[k].name)) set_theme = k; }
   fclose(h);
}
#define RECENT 12
static int core_index(const char *n) { int k; for (k = 0; k < systems; k++) if (!strcmp(sys[k].core, n)) return k; return -1; }
static char rest[2][72 * 900];      /* lines of Favourites and Recent that are hidden now: they stay in the files */
static void load_recent(col_t *c, const char *file, int most)
{
   char l[900], *p, *keep = rest[c == recent]; size_t k = 0; int v = 0; FILE *h = fopen(file, "r"); if (!h) return;
   *keep = 0; while (c->count + c->hid < most && fgets(l, sizeof(l), h)) { l[strcspn(l, "\r\n")] = 0; if ((p = strchr(l, '\t'))) { int s; *p++ = 0; if ((s = core_index(l)) >= 0 && !access(p, R_OK)) { if (age && (v = age_game(p, sys[s].name), age_hides(p, v))) { k += snprintf(keep + k, sizeof(rest[0]) - k, "%s\t%s\n", l, p); c->hid++; continue; } add_game(c, p, s); c->it[c->count - 1].icon = c->it[c->count - 1].own = sys[s].icon; c->it[c->count - 1].lock = age && age_over(v) && fine_find(p) < 0 ? v : 0; } } }
   fclose(h);
}
static void remember(const item_t *g)
{
   static char b[RECENT * 1800]; int i, n = 1, k = snprintf(b, sizeof(b), "%s\t%s\n", sys[g->sys].core, g->path);
   for (i = 0; i < recent->count && n < RECENT; i++) if (strcmp(recent->it[i].path, g->path)) { k += snprintf(b + k, sizeof(b) - k, "%s\t%s\n", sys[recent->it[i].sys].core, recent->it[i].path); n++; }
   snprintf(b + k, sizeof(b) - k, "%s", rest[1]); save_file("recent.txt", b);
}
#define MOST_FAVS 60
static int fav_index(const char *path) { int i; for (i = 0; i < favs->count; i++) if (!strcmp(favs->it[i].path, path)) return i; return -1; }
static int fav_toggle(const item_t *g)      /* 1 added, 0 removed, -1 full */
{
   static char b[MOST_FAVS * 1800]; int i = fav_index(g->path), k = 0, added = i < 0;
   if (added) { if (favs->count + favs->hid >= MOST_FAVS) return -1; { char *p = strdup(g->path); int s = g->sys, shut = g->lock, veil = g->veil; item_t *n; add_game(favs, p, s); n = &favs->it[favs->count - 1]; n->own = sys[s].icon; n->lock = shut; n->veil = veil; n->icon = shut && lock_shut() ? ICON_LOCK : n->own; free(p); } }
   else { memmove(favs->it + i, favs->it + i + 1, (--favs->count - i) * sizeof(item_t)); if (favs->sel >= favs->count) favs->sel = favs->count ? favs->count - 1 : 0; }
   *b = 0; for (i = 0; i < favs->count; i++) k += snprintf(b + k, sizeof(b) - k, "%s\t%s\n", sys[favs->it[i].sys].core, favs->it[i].path);
   snprintf(b + k, sizeof(b) - k, "%s", rest[0]); save_file("favourites.txt", b); return added;
}
/* two brightnesses: the usual one, and the one of low power mode. The message service keeps them (light.txt); light= in settings.txt is for a console without it */
static int set_cap = 28;
static int *level_now(void) { return osd.there && osd.low ? &set_cap : &set_level; }
static const char *level_note(void) { static char b[96]; if (set_level < 0) return "Anywhere: hold R2 and press volume"; if (osd.there && osd.low) snprintf(b, sizeof(b), T("%d%% in low power mode, %d%% without  -  R2 and volume"), set_cap < set_level ? set_cap : set_level, set_level); else snprintf(b, sizeof(b), T("%d%%  -  anywhere: hold R2 and press volume"), set_level); return b; }
static const char *clock_note(void)
{
   static const char mon[][4] = { "Jan", "Feb", "Mar", "Apr", "May", "Jun", "Jul", "Aug", "Sep", "Oct", "Nov", "Dec" }; static char b[96]; time_t s = time(NULL); struct tm m; if (!clock_known()) return "Not set";
   gmtime_r(&s, &m); snprintf(b, sizeof(b), T("%d %s %d, %d:%02d"), m.tm_mday, T(mon[m.tm_mon]), m.tm_year + 1900, m.tm_hour, m.tm_min); return b;
}
static void setting_names(void)
{
   int i; item_t *t = cols[0].it;
   for (i = 0; i < cols[0].count; i++) { const char *v = t[i].act == LANG ? langs[lang_now].name : t[i].act == ORIENT ? turned ? "180\xc2\xb0" : "Default" : t[i].act == THEME ? themes[set_theme].name : t[i].act == SOUND ? set_sound ? "On" : "Off" : t[i].act == INTRO ? set_intro ? "On" : "Off" : t[i].act == DETAIL ? set_fast ? "Half quality" : "Full quality" : t[i].act == REC ? set_rec == 0 ? "Poor but fast: 15fps" : set_rec == 2 ? "Best but slow: 30fps" : "Balanced: 25fps" : t[i].act == RECSND ? set_recsnd ? "1/4 quality" : "Full quality" : t[i].act == LIGHT ? level_note() : t[i].act == CLOCK ? clock_note() : t[i].act == LOWP ? set_low == 1 ? "On" : set_low == 2 ? "Off" : osd.low ? "Automatic: on now" : "Automatic: at 10%, or when the battery drains fast" : t[i].act == GUARD ? !lk.on ? "Set a passcode in the PC app first" : age == AGE_OPEN ? "Unlocked" : age == AGE_CHILD ? "Child: safe only" : age == AGE_TEEN ? "Teen: up to questionable" : "Adult: explicit asks the passcode" : t[i].act == ACHIEVE ? !set_achieve ? "Off" : access(HOME "achievements/games.txt", R_OK) ? "On: no lists on the card yet" : "On: games run a little slower" : t[i].act == PSX ? set_psx ? "pcsx4all" : "PCSX ReARMed" : t[i].act == RESUME ? set_resume ? "On: games open where you closed them" : "Off: games start from the beginning" : NULL; if (v) { free(t[i].note); t[i].note = strdup(v); } }
}
/* Settings has pages of its own: an opened page stands in the place of the list, and B or Left brings the list back */
static struct { const char *name, *note; int icon; col_t c; } sub[] = { { .name = "Video Settings", .note = "Picture detail, recordings", .icon = ICON_LINES }, { .name = "Game Settings", .note = "Resume games, PlayStation emulator", .icon = ICON_PAD }, { .name = "Personalisation", .note = "Language, colour, menu sounds, tutorial", .icon = ICON_PALETTE } };
#define SUBS (int)(sizeof(sub) / sizeof(*sub))
static col_t home; static int sub_open;      /* 0 none, else its number + 1 */
static void sub_show(int n)
{
   if (sub_open) { sub[sub_open - 1].c = cols[0]; cols[0] = home; }
   if (n) { home = cols[0]; cols[0] = sub[n - 1].c; cols[0].sel = 0; cols[0].at = 0; }
   sub_open = n; setting_names();
}
static void subs_make(void)      /* once: they do not depend on what is on the card */
{
   int i; if (sub[0].c.it) return; for (i = 0; i < SUBS; i++) { snprintf(sub[i].c.name, sizeof(sub[i].c.name), "%s", sub[i].name); sub[i].c.icon = sub[i].icon; }
   add(&sub[0].c, "Orientation", "", NULL, ICON_TURN, ORIENT, 0); add(&sub[0].c, "Picture detail", "", NULL, ICON_LINES, DETAIL, 0); add(&sub[0].c, "Recording quality", "", NULL, ICON_FILM, REC, 0); add(&sub[0].c, "Recording sound", "", NULL, ICON_SOUND, RECSND, 0); add(&sub[1].c, "Resume games", "", NULL, ICON_PLAY, RESUME, 0); if (!access(PSX2, R_OK)) add(&sub[1].c, "PlayStation emulator", "", NULL, ICON_DISC, PSX, 0); add(&sub[1].c, "Achievements", "", NULL, ICON_HEART, ACHIEVE, 0);
   lang_list(); if (nlangs) add(&sub[2].c, "Language", "", NULL, ICON_GLOBE, LANG, 0); add(&sub[2].c, "Colour", "", NULL, ICON_PALETTE, THEME, 0); add(&sub[2].c, "Menu sounds", "", NULL, ICON_SOUND, SOUND, 0); add(&sub[2].c, "Start-up show", "", NULL, ICON_SPARK, INTRO, 0); add(&sub[2].c, "Tutorial", "The buttons, and looking after the card", NULL, ICON_PAD, TOUR, 0);
}
/* ---- pictures, music, films and books: the media program shows them, the menu only lists them. it->sys: which kind */
static struct { double at; char *path; char extra[24]; } *stops; static int nstops;      /* where films and books were left, from the media program's own list */
static void stops_read(void) { char l[1000], *p; void *n; FILE *h = fopen(MINE "places.txt", "r"); if (!h) return; while (nstops < 300 && fgets(l, sizeof(l), h)) { l[strcspn(l, "\r\n")] = 0; if ((p = strchr(l, '\t')) && (n = realloc(stops, (nstops + 1) * sizeof(*stops)))) { stops = n; stops[nstops].at = atof(l); stops[nstops++].path = strdup(p + 1); } } fclose(h); }
static int music_was = -2;
static int music_row(void)      /* the first line of the Music column while there is a player. 1 = something changed */
{
   static uint32_t song; int on = music_was, i, now_on = music_there() ? mus->on != 0 : -1; char b[400]; item_t *t = NULL;
   for (i = 0; i < ncols && !t; i++) if (cols[i].icon == ICON_NOTE && cols[i].count && cols[i].it[0].icon == ICON_NOTE) t = &cols[i].it[0];
   if (!t || (now_on == on && (now_on < 0 || song == mus->song))) return 0;
   on = music_was = now_on; if (on >= 0) song = mus->song; free(t->title); free(t->note); if (on < 0) { free(t->path); t->path = NULL; t->title = strdup("Nothing is playing"); t->note = strdup("Choose a song below"); return 1; }
   t->title = strdup(mus->title); snprintf(b, sizeof(b), "%s%s%s", T(on ? "Now playing" : "Paused"), *mus->artist ? "  -  " : "", mus->artist); t->note = strdup(b); return 1;
}
static void media_col(const char *kind, int icon)
{
   const kind_t *k = kind_find(kind); col_t *c = column(k->name, icon); files_t l; int i, j, song = !strcmp(kind, "music"), film = !strcmp(kind, "movie"), at = (int)(k - kinds); char b[300], note[300], *p; files_of(&l, k);
   if (song && l.n && music_there()) { add(c, "Now playing", "", "=", ICON_NOTE, MEDIA, at); music_row(); }
   if (song && l.n) { if (l.n == 1 && !lang_now) snprintf(note, sizeof(note), "1 song, in any order"); else snprintf(note, sizeof(note), T("%d songs, in any order"), l.n); add(c, "Play all", note, "*", ICON_PLAY, MEDIA, at); }
   for (i = 0; i < l.n; i++)
   {
      const char *f = l.f[i].path, *s = strrchr(f, '/') + 1, *d = strrchr(f, '.'); int v = age ? age_file(f) : 0; snprintf(b, sizeof(b), "%s", s); if ((p = strrchr(b, '.'))) *p = 0; *note = 0;
      if (song || film) { const char *q = s - 1; while (q > f && q[-1] != '/') q--; if (strchr(f + sizeof(CARD) - 1, '/') < s - 1) snprintf(note, sizeof(note), "%.*s", (int)(s - 1 - q), q); } else { snprintf(note, sizeof(note), "%.8s", d + 1); for (p = note; *p; p++) *p = toupper((uint8_t)*p); }
      for (j = 0; j < nstops; j++) if (!strcmp(stops[j].path, f)) { size_t z = strlen(note); int t = (int)stops[j].at; if (z) z += snprintf(note + z, sizeof(note) - z, "  -  "); if (film) snprintf(note + z, sizeof(note) - z, T("goes on at %d:%02d:%02d"), t / 3600, t / 60 % 60, t % 60); else if (in_list(f, "pdf")) snprintf(note + z, sizeof(note) - z, T("page %d"), t + 1); else snprintf(note + z, sizeof(note) - z, "%s", T("started")); break; }
      { item_t *n = add(c, b, note, f, 0, MEDIA, at); n->lock = age_over(v) ? v : 0; } free(l.f[i].path);
   }
   free(l.f);
}
static int locked;      /* how many things have a padlock (lock.h) */
static void lock_marks(void)      /* with a padlock or without, as things are now. For a child or a teen the passcode takes it off one thing */
{
   int i, k, shut = lock_shut(); char one[1000] = ""; FILE *h = shut ? fopen(LOCK_ONE, "r") : NULL; if (h) { if (fgets(one, sizeof(one), h)) one[strcspn(one, "\n")] = 0; fclose(h); }
   for (locked = i = 0; i < ncols; i++) for (k = 0; k < cols[i].count; k++) if (cols[i].it[k].lock) { item_t *t = &cols[i].it[k]; int s = shut && !(*one && t->path && !strcmp(one, t->path)); t->icon = s ? ICON_LOCK : t->own; t->veil = s && t->lock == 2; locked++; }
}
static int named(const item_t *t) { return t->path && (*t->path == '/' || *t->path == '='); }      /* a name, not one of our own texts */
static const char *title(const item_t *t) { return t->veil ? T(VEILED) : named(t) ? t->title : T(t->title); }      /* what anyone may read */
static const char *note_(const item_t *t) { return t->veil ? T("Adult") : named(t) ? t->note : T(t->note); }
static void how_many(char *b, size_t n, int kind, int k) { if (k == 1 && !lang_now) snprintf(b, n, kind == 2 ? "1 recording" : "1 picture"); else snprintf(b, n, T(kind == 2 ? "%d recordings" : "%d pictures"), k); }
static void album_col(void)
{
   static const int icon[] = { ICON_CAMERA, ICON_PHOTO, ICON_FILM }; static const char *const none[] = { "None yet", "Put pictures in the Photo folder of the card", "None yet" }; col_t *c = column("Album", ICON_PHOTO); int i; char b[60];
   for (i = 0; i < 3; i++) { files_t l; files_of(&l, &kinds[i]); how_many(b, sizeof(b), i, l.n); add(c, kinds[i].name, l.n ? b : none[i], l.n ? "" : NULL, icon[i], MEDIA, i); while (l.n) free(l.f[--l.n].path); free(l.f); }
}
static void album_again(void)      /* a screenshot was taken while the menu is on */
{
   files_t l; char b[60]; int i; item_t *t = NULL; for (i = 0; i < ncols && !t; i++) if (cols[i].it && cols[i].it[0].act == MEDIA && cols[i].it[0].sys == 0) t = &cols[i].it[0];
   if (!t) return; files_of(&l, &kinds[0]); if (l.n) { how_many(b, sizeof(b), 0, l.n); free(t->note); t->note = strdup(b); if (!t->path) t->path = strdup(""); } while (l.n) free(l.f[--l.n].path); free(l.f);
}
static void place_keep(void) { FILE *h = fopen("/tmp/front_at", "w"); const item_t *i = &cols[cur].it[cols[cur].sel]; if (h) { fprintf(h, "%s\n%s\n%s\n", cols[cur].name, i->title, i->path ? i->path : ""); fclose(h); } }
static void place_find(void)
{
   char a[64] = "", b[300] = "", p[900] = ""; int i, k; FILE *h = fopen("/tmp/front_at", "r"); if (!h) return; if (fgets(a, sizeof(a), h) && fgets(b, sizeof(b), h) && fgets(p, sizeof(p), h)) {} fclose(h); a[strcspn(a, "\n")] = b[strcspn(b, "\n")] = p[strcspn(p, "\n")] = 0;
   for (i = 0; i < ncols; i++) if (!strcmp(cols[i].name, a)) { cur = i; cur_at = i; for (k = 0; k < cols[i].count; k++) if (!strcmp(cols[i].it[k].title, b) && (!*p || !cols[i].it[k].path || !strcmp(cols[i].it[k].path, p))) { cols[i].sel = k; cols[i].at = k; break; } break; }
}
static int guarded(void) { return age && (locked || hidden); }      /* is there anything other programs would show? */
static const char *empty_text(const col_t *c) { return c->hid ? "Nothing for this age. See Settings, Parental controls." : c == favs ? "Press Y on a game to keep it here." : c == recent ? "Games you play will be listed here." : c->icon == ICON_NOTE ? "Put songs in the Music folder of the card." : c->icon == ICON_FILM ? "Put films in the Movie folder of the card." : "Put EPUB, PDF or text files in the Ebook folder."; }
static void build(void)
{
   col_t *c = column("Settings", ICON_GEAR); int i;
   add(c, "Brightness", "", NULL, ICON_SUN, LIGHT, 0); add(c, "Low power mode", "", NULL, ICON_LEAF, LOWP, 0);
   subs_make(); for (i = 0; i < SUBS; i++) add(c, sub[i].name, sub[i].note, NULL, sub[i].icon, PAGE, i + 1);
   add(c, "Clock", "", NULL, ICON_CLOCK, CLOCK, 0); add(c, "Parental controls", "", NULL, ICON_LOCK, GUARD, 0);
   { static char about[80]; snprintf(about, sizeof(about), "SF3001 by LukieD4, build %d", BUILD);
   add(c, "About", about, NULL, ICON_INFO, ABOUT, 0); } setting_names();
   stops_read(); album_col(); media_col("music", ICON_NOTE); media_col("movie", ICON_FILM); media_col("book", ICON_BOOK);
   favs = column("Favourites", ICON_HEART); load_recent(favs, MINE "favourites.txt", MOST_FAVS); recent = column("Recent", ICON_CLOCK); load_recent(recent, MINE "recent.txt", RECENT);
   first_sys = ncols; for (i = 0; i < systems; i++) games(i);
   c = column("Tools", ICON_TOOLS); add(c, "Surprise me", "Picks one of your games", NULL, ICON_DICE, LUCKY, 0); add(c, "Sleep", "Any button wakes it", NULL, ICON_MOON, NAP, 0); add(c, "Restart", "Starts the console again", NULL, ICON_POWER, OFF, 0); add(c, "Check-up", "Battery, memory, card and processor", NULL, ICON_PULSE, CHECK, 0); add(c, "RetroArch", "All of its own menus and settings", NULL, ICON_PAD, RETRO, 0); add(c, "Original menu", "Until the console is next switched on", NULL, ICON_DOOR, STOCK, 0);
   cur = recent->count ? first_sys - 1 : ncols > first_sys + 1 ? first_sys : ncols - 1; cur_at = cur;
}

static void build_new(void)      /* after a change of the Parental controls */
{
   int i, k; for (i = 0; i < ncols; i++) { for (k = 0; k < cols[i].count; k++) { free(cols[i].it[k].title); free(cols[i].it[k].note); free(cols[i].it[k].path); } free(cols[i].it); } ncols = 0;
   while (nevery) { nevery--; free(every[nevery].path); free(every[nevery].title); } while (nstops) free(stops[--nstops].path); hidden = 0; music_was = -2; lock_load(); build(); lock_marks();
}

/* ---- one picture */
#define CX 214
#define CY 142
static float faint = 1;      /* behind a window */
static struct { const item_t *t; int x, y; } spot;      /* where the big title was put at full strength, also while the list moves */
static void menu_picture(float in)      /* in: 0..1, arriving */
{
   int k, i; float side = (1 - in) * 90; col_t *c = &cols[cur]; in *= faint; spot.t = NULL;
   for (k = 0; k < ncols; k++)
   {
      float p = k - cur_at, near = clampf(1 - fabsf(p), 0, 1), xf = CX + p * 128 + side; int id = cols[k].icon, x = (int)xf, large = near > .5f, halo = parts((near - .5f) * .8f * in), s_icon = parts(large ? in : in * .62f), s_name = near > .01f ? parts(in * near) : 0;      /* all numbers first, then the drawing */
      if (x < -60 || x > W + 60) continue;
      if (large) { paint_id(HALO, x - 90, CY - 90, halo, WHITE_INK); paint_id(id, x - 36, CY - 36, s_icon, WHITE_INK); } else paint_id(id + 1, x - 20, CY - 20, s_icon, WHITE_INK);
      if (s_name) text_ink(FONT_SMALL, cols[k].name, x - width(FONT_SMALL, cols[k].name) / 2, CY + 42, s_name, 0, 0);
   }
   if (!c->count) text(FONT_MID, empty_text(c), CX + 66 + (int)side, 262, in * .7f, W - CX - 80);
   for (i = (int)c->at - 4; i < c->count && i < (int)c->at + 8; i++)
   {
      float p = i - c->at, near = clampf(1 - fabsf(p), 0, 1), y = p >= 0 ? 262 + 50 * p : p <= -1 ? 34 + 50 * (p + 1) : 262 + p * 228, s = in, x = CX + side; item_t *t;
      if (i < 0 || y < -40 || y > H) continue;
      t = &c->it[i]; if (y > 380) s *= clampf((H - 44 - y) / 50, 0, 1);
      if (p < 0 && p > -1) s *= fabsf(p * 2 + 1);      /* passing behind the row of icons */
      if (p <= -1) s *= clampf((y + 30) / 60, 0, 1);
      { int xi = (int)x, yi = (int)y, id = (t->icon ? t->icon : c->icon) + 1, note = *note_(t) != 0, large = near > .5f, raw = text_raw++, s_dark = parts(s * .35f), s_icon = parts(s * (.45f + .55f * near)), s_title = parts(large ? s : s * .72f), s_note = large ? parts(s * .75f * (near * 2 - 1)) : 0;
      paint_id(id, xi - 19, yi - 5, s_dark, 0); paint_id(id, xi - 20, yi - 7, s_icon, WHITE_INK);
      if (large && s_title >= 256) { spot.t = t; spot.x = xi + 40; spot.y = yi - 8 - (note ? 6 : 0); }
      if (large) { text_ink(FONT_BIG, title(t), xi + 40, yi - 8 - (note ? 6 : 0), s_title, s_title * 11 / 20, W - CX - 70); if (note) text_ink(FONT_SMALL, note_(t), xi + 41, yi + 21, s_note, s_note * 11 / 20, W - CX - 70); }
      else text_ink(FONT_MID, title(t), xi + 40, yi, s_title, s_title * 11 / 20, W - CX - 70); text_raw = raw; }
   }
   shade = 0;
}
/* The game that is set aside, asleep in memory: start.sh writes its process number, emulator and path */
static struct { int pid; char core[300], path[900]; } parked;
static void parked_read(void)
{
   char l[900] = "", exe[40]; FILE *h = fopen("/tmp/parked", "r"); parked.pid = 0; if (!h) return;
   if (fgets(l, sizeof(l), h) && fgets(parked.core, sizeof(parked.core), h) && fgets(parked.path, sizeof(parked.path), h)) parked.pid = atoi(l);
   fclose(h); parked.core[strcspn(parked.core, "\n")] = parked.path[strcspn(parked.path, "\n")] = 0; snprintf(exe, sizeof(exe), "/proc/%d/exe", parked.pid); if (parked.pid && readlink(exe, l, sizeof(l)) <= 0) parked.pid = 0;      /* it is gone */
}
#define RESUME "Press START to Resume Game"
static const char *parked_name(void) { static char b[300]; const char *s = strrchr(parked.path, '/'); char *d; snprintf(b, sizeof(b), "%s", s ? s + 1 : parked.path); if ((d = strrchr(b, '.')) && strlen(d) < 6) *d = 0; return b; }
static int adult;      /* Adult mode is on: everything is open until Select is pressed */
/* top left, quietly: which build this is. It makes room for the red dot of a recording */
static void build_sign(float in) { char b[24]; snprintf(b, sizeof(b), "build %d", BUILD); text(FONT_SMALL, b, osd.rec ? 42 : 24, 14, in * .5f, 0); if (adult) text(FONT_SMALL, "Adult Mode, press Select", 150, 14, in * .9f, 0);
}
static void hints(float in, const char *say)
{
   static const char *h[4] = { "A  Open", "Y  Favourite", "L1 / R1  Jump", "In a game: Start + Select for saves and recording" }; int x = W - 24, k, game = cur >= first_sys - 2 && cur < ncols - 1, tune = mus && mus->pid && mus->on;
   if (say) { text(FONT_SMALL, say, 24, H - 32, in, W - 48); return; }
   if (tune) { stamp(ICON_NOTE + 1, 18, H - 43, in * .8f); text_raw++; text(FONT_SMALL, mus->title, 58, H - 32, in * .85f, 330); text_raw--; }      /* what is playing, instead of the longest hint */
   if (sub_open && !cur) { x -= width(FONT_SMALL, "B  Back"); text(FONT_SMALL, "B  Back", x, H - 32, in * .55f, 0); x -= 28; }
   for (k = 3 - tune; k >= 0; k--) { if ((k == 1 && !game) || (k == 3 && !game) || (k == 2 && !game && cols[cur].count < 12)) continue; x -= width(FONT_SMALL, h[k]); text(FONT_SMALL, h[k], x, H - 32, in * .55f, 0); x -= 28; }
}
/* ---- letters our own fonts lack (Chinese names, for example) are drawn from the fonts on the card. A thread of its own does that ahead of time, so that moving to a tab never waits for the card */
static struct { pthread_t thread; int on; volatile int quit; char *names[400]; int n; } ahead;
static void *ahead_run(void *x)
{
   int i, f; const uint8_t *b; (void)x; rare_worker = 1; setpriority(PRIO_PROCESS, syscall(SYS_gettid), 5);
   for (f = 0; f < 2; f++) for (i = 0; i < ahead.n; i++) { const char *s = ahead.names[i]; while (*s && !ahead.quit && rare.n < 2400) letter(f ? FONT_BIG : FONT_MID, next_char(&s), &b); }
   __sync_synchronize(); rare.busy = 0; return NULL;
}
static int foreign(const char *s) { while (*s) if (next_char(&s) > 255) return 1; return 0; }
static void letters_ahead(void)
{
   int i, k, c; for (k = 0; k < ncols; k++) { c = (cur + k) % ncols; for (i = 0; i < cols[c].count && ahead.n < 400; i++) if (foreign(cols[c].it[i].title)) ahead.names[ahead.n++] = strdup(cols[c].it[i].title); }
   if (!ahead.n) return;
   rare.busy = 1; if (!pthread_create(&ahead.thread, NULL, ahead_run, NULL)) ahead.on = 1; else rare.busy = 0;
}
static void letters_done(void) { if (ahead.on) { ahead.quit = 1; pthread_join(ahead.thread, NULL); ahead.on = 0; } ahead.quit = 0; while (ahead.n) free(ahead.names[--ahead.n]); }
/* ---- how much of the time the processor was idle, for the log */
static void idle_note(void)
{
   static unsigned long long was[2]; unsigned long long v[8] = { 0 }, all = 0; int i; FILE *h = fopen("/proc/stat", "r"); if (!h) return;
   if (fscanf(h, "cpu %llu %llu %llu %llu %llu %llu %llu %llu", v, v + 1, v + 2, v + 3, v + 4, v + 5, v + 6, v + 7) == 8) { for (i = 0; i < 8; i++) all += v[i]; if (was[0] && all > was[0]) fprintf(stderr, "[front] processor idle %d%% of the time here\n", (int)((v[3] + v[4] - was[1]) * 100 / (all - was[0]))); was[0] = all; was[1] = v[3] + v[4]; }
   fclose(h);
}
/* ---- the big title, looked for in the finished picture. On the console it was sometimes missing for a moment after a pause, and nobody knows why yet */
static uint32_t t_calm;      /* when the menu last stood still */
static int title_lost(const uint16_t *page, int again)
{
   static int told, letters, solid; int of, empty, bad, x = CX + 40, y; const col_t *c = &cols[cur]; const item_t *t; uint32_t sum = 0, i; const mask_t *m = &masks[FONT_BIG];
   if (!c->count || c->sel < 0 || c->sel >= c->count) return 0;
   t = &c->it[c->sel]; y = 262 - 8 - (*note_(t) ? 6 : 0);
   if (c->at != c->sel) { if (!spot.t) return 0; t = spot.t; x = spot.x; y = spot.y; }      /* on its way */
   text_raw++; bad = line_missing(page, FONT_BIG, title(t), x, y, W - CX - 70, &of, &empty); text_raw--;
   if (solid && bad * 4 <= of && !(empty > 1 && of == 0)) return 0;
   for (i = 0; i < 3000; i++) sum = sum * 31 + art[m->at + i]; if (!solid) letters = sum, solid = 1;
   if (bad * 4 <= of && !(empty > 1 && of == 0)) return 0;
   if (told++ < 40) fprintf(stderr, "[front] title missing%s: %d of %d points, %d letters empty, letters %s; drawn at %d with shadow %d, cut %d, %d letters painted; page %d, %u ms after a rest; note %d, %.24s\n", again ? again == 2 ? " while resting" : " again" : "", bad, of, empty, solid && (int)sum == letters ? "whole" : "CHANGED", big.s, big.dark, big.cut, big.letters, fb.page, t_calm ? now_ms() - t_calm : 0, *note_(t) != 0, title(t));
   return 1;
}
/* ---- the background costs most of the time a picture takes. While it stands still it is drawn once and copied after that */
static void backdrop_kept(uint32_t ms, float power)
{
   static uint16_t *copy; static uint32_t at; static float how; static int theme = -1, full, back; int same = copy && at == ms && how == power && theme == set_theme && back == ink_back;
   if (same && full) { memcpy(fb.px, copy, W * H * 2); return; }
   backdrop(ms, 1, power); if (!copy) copy = malloc(W * H * 2);
   if (same) { memcpy(copy, fb.px, W * H * 2); full = 1; } else full = 0;      /* the second time the same is asked for */
   at = ms; how = power; theme = set_theme; back = ink_back;
}
#include "tour.h"
#include "guard.h"
/* ---- windows over the menu: brightness, music volume, clock, check-up */
static int edit, field, when[5]; static uint32_t clock_rate;
static void clock_open(void) { time_t s = clock_known() ? time(NULL) : 1798761600; struct tm m; gmtime_r(&s, &m); when[0] = m.tm_mday; when[1] = m.tm_mon + 1; when[2] = m.tm_year + 1900; when[3] = m.tm_hour; when[4] = m.tm_min; field = 3; }
static void clock_turn(int by)
{
   static const int lo[] = { 1, 1, 2025, 0, 0 }, hi[] = { 31, 12, 2099, 23, 59 }; int top = field ? hi[field] : month_days(when[1], when[2]);
   when[field] += by; if (when[field] > top) when[field] = lo[field]; if (when[field] < lo[field]) when[field] = top;
   if (when[0] > month_days(when[1], when[2])) when[0] = month_days(when[1], when[2]);
}
static void clock_set(void)
{
   struct tm m; struct timeval v = { 0, 0 }; int d; memset(&m, 0, sizeof(m)); m.tm_mday = when[0]; m.tm_mon = when[1] - 1; m.tm_year = when[2] - 1900; m.tm_hour = when[3]; m.tm_min = when[4]; v.tv_sec = timegm(&m);
   if (settimeofday(&v, NULL)) { fprintf(stderr, "[front] clock refused: %s\n", strerror(errno)); return; }
   if ((d = open("/tmp/clock_ok", O_WRONLY | O_CREAT, 0666)) >= 0) close(d);
   clock_guess = 0; tell("guess 0"); clock_save(0);
}
static uint32_t counter(void)      /* the processor's own counter */
{
#ifdef __mips__
   uint32_t v; __asm__ volatile("rdhwr %0, $2" : "=r"(v)); return v;
#else
   return 0;
#endif
}
static int processor_mhz(void)
{
   struct timespec a, b; uint32_t c, step = 2; double us; clock_gettime(CLOCK_MONOTONIC, &a); c = counter(); usleep(40000); c = counter() - c; clock_gettime(CLOCK_MONOTONIC, &b);
#ifdef __mips__
   __asm__ volatile("rdhwr %0, $3" : "=r"(step));
#endif
   if (getenv("FRONT_FILM") || step < 1 || step > 8) step = 2;
   us = (b.tv_sec - a.tv_sec) * 1e6 + (b.tv_nsec - a.tv_nsec) / 1e3; return (int)(c / us * step + .5);
}
static void check_line(int n, const char *a, const char *b) { text(FONT_MID, a, 190, 142 + n * 31, .6f, 0); text(FONT_MID, b, 370, 142 + n * 31, 1, 310); }
static void window(void)
{
   char b[120]; int i, x; static const int y0[] = { 0, 160, 150, 84, 160 }, h[] = { 0, 160, 180, 312, 160 };
   if (edit == NONE) return;
   fill(152, y0[edit], 550, h[edit], 26, .84f, INK(10, 11, 16));
   if (edit == E_LIGHT)
   {
      int lv = *level_now(); snprintf(b, sizeof(b), "%s  %d%%", T(level_now() == &set_cap ? "Brightness in low power mode" : "Brightness"), lv); middle(FONT_MID, b, 184, 1); stamp(ICON_SUN + 1, 184, 216, .9f);
      fill(238, 230, 420, 12, 6, .25f, WHITE_INK); fill(238, 230, 12 + 408 * lv / 100, 12, 6, 1, WHITE_INK); middle(FONT_SMALL, "Left / Right  Change      A  Done", 280, .6f);
   }
   else if (edit == E_CLOCK)
   {
      static const char *const mon[] = { "Jan", "Feb", "Mar", "Apr", "May", "Jun", "Jul", "Aug", "Sep", "Oct", "Nov", "Dec" }; static const int at[] = { 206, 268, 344, 480, 568 }, wide[] = { 54, 68, 90, 62, 62 };
      middle(FONT_SMALL, "Date and time", 168, .7f);
      for (i = 0; i < 5; i++) { if (i == 1) snprintf(b, sizeof(b), "%s", T(mon[when[1] - 1])); else snprintf(b, sizeof(b), i > 2 ? "%02d" : "%d", when[i]); x = at[i] + (wide[i] - width(FONT_BIG, b)) / 2; if (i == field) { fill(at[i], 212, wide[i], 50, 12, .95f, WHITE_INK); { const char *s = b; while (*s) { const mask_t *m = &masks[FONT_BIG + next_char(&s) - 32]; if (m->w) paint(m - masks, x + m->x, 220 + m->y, 1, INK(10, 11, 16)); x += m->adv; } } } else text(FONT_BIG, b, x, 220, .9f, 0); }
      text(FONT_BIG, ":", 550, 218, .9f, 0); middle(FONT_SMALL, "Left / Right  Choose      Up / Down  Change      A  Set      B  Cancel", 292, .6f);
   }
   else
   {
      struct statvfs v; struct timespec up; long total = 0, avail = 0, k; FILE *f; int n = 0; middle(FONT_MID, "Check-up", 102, 1);
      if (osd.there) snprintf(b, sizeof(b), "%d%%  (%d mV)%s", osd.bat, osd.mv, T(osd.charge ? ", charging" : osd.low ? ", low power" : "")); else snprintf(b, sizeof(b), "not known");
      check_line(n++, "Battery", b);
      if ((f = fopen("/proc/meminfo", "r"))) { while (fgets(b, sizeof(b), f)) { if (sscanf(b, "MemTotal: %ld", &k) == 1) total = k; if (sscanf(b, "MemAvailable: %ld", &k) == 1) avail = k; } fclose(f); }
      snprintf(b, sizeof(b), T("%ld of %ld MB free"), avail / 1024, total / 1024); check_line(n++, "Memory", b);
      if (osd.card && !statvfs(CARD, &v)) { double u = v.f_frsize / 1e9; snprintf(b, sizeof(b), T("%.1f of %.1f GB free"), v.f_bavail * u, v.f_blocks * u); check_line(n++, "SD card", b); }
      if (clock_rate) { snprintf(b, sizeof(b), "%u MHz", clock_rate); check_line(n++, "Processor", b); }
      clock_gettime(CLOCK_MONOTONIC, &up); check_line(n++, "Switched on for", long_time(up.tv_sec)); for (total = i = 0; i < nplayed; i++) total += played[i].s;
      check_line(n++, "Played in all", long_time(total)); middle(FONT_SMALL, "B  Close", 362, .6f);
   }
}
static void name_picture(float white, float glow)
{
   const mask_t *m = &masks[NAME]; int x = (W - m->w) / 2, y = (H - m->h) / 2; stamp(NAME_GLOW, x, y, glow); stamp(NAME, x, y, white);
}

/* ---- sleep and power */
static int backlight(int to)      /* to < 0: only ask */
{
   int v = -1, d = open("/dev/backlight", O_RDWR); if (d < 0) return -1;
   if (to < 0) { if (read(d, &v, 4) != 4) v = -1; } else { v = to; if (write(d, &v, 4) != 4) v = -1; }
   fsync(d); close(d); return v;
}
static void nap(uint32_t t, int asked)      /* asked: chosen in the menu, which also stops the music. By itself only the screen goes dark */
{
   int tune = music_there() && mus->on;
   int light = backlight(-1), i, calm = 0, helped = osd.there; if (light < 1 || light > 255) light = 153;      /* the console's own starting value */
   lock_again(); play(SND_BACK); for (i = 0; i <= 12 && !stop; i++) { set_light(1 - i / 12.f); backdrop(t, 1, .55f); if (i < 12) menu_picture(1 - i / 12.f); screen_show(); }
   if (tune && asked) { mus->on = 0; usleep(150000); }
   snd.rest = asked || !tune; ioctl(fb.fd, FBIOBLANK, 1); if (helped) { tell("sleep 1"); i = 0; } else i = backlight(0); fprintf(stderr, "[front] asleep, light was %d, off %d\n", light, i);
   while (!stop) { uint32_t b = buttons(); if (!b) calm = 1; else if (calm) break; usleep(60000); }      /* the processor idles here */
   ioctl(fb.fd, FBIOBLANK, FB_BLANK_UNBLANK); if (helped) tell("sleep 0"); else backlight(light); snd.rest = 0; lock_marks(); if (tune && asked) mus->on = 1; fprintf(stderr, "[front] awake\n");
}
static void step(col_t *c, int by) { int to = c->sel + by; to = to < 0 ? 0 : to >= c->count ? c->count - 1 : to; if (to != c->sel && c->count) { c->sel = to; play(SND_MOVE); } }
static void jump(col_t *c, int dir)      /* to the next first letter */
{
   int i = c->sel, was; if (!c->count) return;
   was = toupper((uint8_t)*c->it[i].title);
   while (i + dir >= 0 && i + dir < c->count && toupper((uint8_t)*c->it[i].title) == was) i += dir;
   if (dir < 0) { was = toupper((uint8_t)*c->it[i].title); while (i > 0 && toupper((uint8_t)*c->it[i - 1].title) == was) i--; }
   if (i != c->sel) { c->sel = i; play(SND_SLIDE); }
}

/* One line in an emulator's own options file */
static void choice(const char *dir, const char *file, const char *key, int on)
{
   static char in[32768], out[33000]; char tmp[200]; size_t n = 0, k = 0; char *p; FILE *h; int seen = 0;
   if ((h = fopen(file, "r"))) { n = fread(in, 1, sizeof(in) - 1, h); fclose(h); } in[n] = 0;
   for (p = in; *p; ) { size_t l = strcspn(p, "\n"), e = l + (p[l] == '\n'); if (!strncmp(p, key, strlen(key))) { if (!seen++) k += sprintf(out + k, "%s = \"%s\"\n", key, on ? "enabled" : "disabled"); } else { memcpy(out + k, p, e); k += e; } p += e; }
   if (!seen) { if (k && out[k - 1] != '\n') out[k++] = '\n'; k += sprintf(out + k, "%s = \"%s\"\n", key, on ? "enabled" : "disabled"); }
   out[k] = 0; snprintf(tmp, sizeof(tmp), "%s.new", file);
   if (n < sizeof(in) - 1 && strcmp(in, out)) { mkdir(HOME "config", 0777); mkdir(dir, 0777); if ((h = fopen(tmp, "w"))) { int ok = fputs(out, h) >= 0 && !fflush(h) && !fsync(fileno(h)); if (!fclose(h) && ok && !rename(tmp, file)) card_settle(); } }
}
/* The second PlayStation emulator, if it is chosen, on the card and knows this kind of file */
static int second(const item_t *g) { const char *e = strrchr(g->path, '.'); return set_psx && !strcmp(sys[g->sys].core, PSX1) && e && (!strcasecmp(e, ".cue") || !strcasecmp(e, ".bin") || !strcasecmp(e, ".img") || !strcasecmp(e, ".iso") || !strcasecmp(e, ".pbp")) && !access(PSX2, R_OK); }
/* Pass our settings on: in the emulator's own options, the rest in a small extra settings file */
static void choices(int game)
{
   FILE *h; choice(HOME "config/PCSX-ReARMed", OPTS, "pcsx_rearmed_gpu_unai_skipline", set_fast || osd.low); if (set_psx) choice(HOME "config/pcsx4all", HOME "config/pcsx4all/pcsx4all.opt", "pcsx4all_half_quality", set_fast || osd.low);
   if ((h = fopen("/tmp/front.cfg", "w"))) { fprintf(h, "savestate_auto_save = \"%s\"\nsavestate_auto_load = \"%s\"\nsavestate_file_compression = \"false\"\nquit_press_twice = \"false\"\nscreenshot_directory = \"" HOME "screenshots\"\n", set_resume ? "true" : "false", set_resume ? "true" : "false");
      {      /* RetroArch's own menu, in a game: no other games from there, and for a child or a teen no settings either */
         static const char *const doors[] = { "menu_show_load_content", "menu_show_load_disc", "content_show_history", "content_show_favorites", "content_show_playlists", "menu_show_restart_retroarch" /* it would come back without these settings */ }; const char *open = game && guarded() ? "false" : "true"; int i;
         for (i = 0; i < (int)(sizeof(doors) / sizeof(*doors)); i++) fprintf(h, "%s = \"%s\"\n", doors[i], open); fprintf(h, "kiosk_mode_enable = \"%s\"\n", game && (age == AGE_CHILD || age == AGE_TEEN) ? "true" : "false");
      }
      fclose(h); }
}

int main(int argc, char **argv)
{
   int first = 0, resting = 0, boot = 0, failed = 0, media = 0, stock = 0, off = 0, cold = 0, dimmed = 0, calm = 0, dirty = 0, greeted = 0, recalled = 0, was_low = 0, had_card = 0, shots = -1, lost = 0, tries = 0; uint32_t osd_at = 0, beat = 0, checks = 0, wrong = 0, looks = 0, idle, told = 0, saved_at, drift; long sign = 0; int i, code = 0, frames = 0; uint32_t t0, last, held = 0xffff, next = 0, ready, said = 0; item_t *go = NULL; const char *say = NULL; uint32_t work = 0, worst = 0;
   for (i = 1; i < argc; i++) { boot |= !strcmp(argv[i], "boot"); failed |= !strcmp(argv[i], "failed"); off |= !strcmp(argv[i], "off"); media |= !strcmp(argv[i], "media"); stock |= !strcmp(argv[i], "stock"); }
   if (getenv("FRONT_FILM")) film_ms = atoi(getenv("FRONT_FILM"));
   signal(SIGTERM, on_signal); signal(SIGINT, on_signal); signal(SIGHUP, on_signal);
   mkdir(MINE, 0777); load_settings(); turn_tell(); lang_list(); lang_letters(); cold = boot; first = cold && access(MINE TOUR_SEEN, F_OK) && errno == ENOENT; boot = boot && set_intro; if (first) lang_names(); clock_begin(); played_begin(); srand((unsigned)time(NULL) ^ now_ms() * 7919u); clock_rate = processor_mhz(); tables();
   if (!screen_open()) { fprintf(stderr, "[front] no screen: %s\n", strerror(errno)); return 1; }
   sound_open(); t0 = last = now_ms();
   if (boot) { set_light(0); play(SND_CHIME); name_picture(.35f, 0); }
   if (music_there()) mus->page = 0; music_loud(); read_systems(); unlink(LOCK_ONE); lock_load(); build(); lock_marks(); if (media) place_find();
   for (i = 0; i < ncols; i++) fprintf(stderr, "[front] %s: %d\n", cols[i].name, cols[i].count);
   if (lk.on) fprintf(stderr, "[front] parental controls: %s, %d with a padlock, %d hidden, %d allowed\n", age_word[age], locked, hidden, nfine);
   fprintf(stderr, "[front] lists ready in %u ms, %d pages; processor %u MHz\n", now_ms() - t0, fb.pages, clock_rate); mlockall(MCL_CURRENT);      /* keep working after the card is pulled out */
   idle = saved_at = drift = now_ms(); if (wave_on) drift = wave_at;      /* the waves go on where the program before left them */
   if (!boot) t0 = now_ms() - 2800;
   ready = 2800; if (failed) { say = media ? "That file could not be opened." : "That game did not start. The card may not hold all of it, or this emulator cannot run it."; said = now_ms(); }
   if (off) { say = "The console did not restart. Everything is saved: you can use the power switch."; said = now_ms(); }
   parked_read(); letters_ahead(); idle_note(); if (stock && (!guarded() || lock_ask(drift, "Original menu", NULL))) code = 12;
   while (!stop && !code)
   {
      uint32_t t = now_ms(), at = t - t0, b = buttons(), press, spent; float dt = (t - last) / 1000.f, k, in = ease((at - (float)ready) / 450); col_t *c; struct timespec a, z;
      last = t; if (dt > .1f) dt = .1f;
      press = b & ~held; if (b != held) next = t + 380; else if (b & (UP | DOWN | LEFT | RIGHT | L1 | R1) && (int32_t)(t - next) >= 0) { press = b & (UP | DOWN | LEFT | RIGHT | L1 | R1); next = t + 85; }
      held = b;
      if (t - osd_at > 250 || !osd_at)      /* news from the message service */
      {
         osd_at = t | 1; osd_read(); if (parked.pid) { parked_read(); if (!parked.pid) sign = 0; } if (music_row()) sign = 0; if ((i = lock_open()) != adult) { lock_marks(); adult = i; sign = 0; } if (osd.there && osd.shots != shots) { if (shots >= 0) { album_again(); sign = 0; } shots = osd.shots; }
         if (osd.there)
         {
            if (!osd.menu && t - told > 1500) { told = t; if (!greeted) { if (cold && set_level > 0 && access(MINE "light.txt", F_OK)) tell("light %d", set_level); else { set_level = osd.base; dirty = 1; } set_cap = osd.cap; } tell("menu 1"); tell("guess %d", clock_guess); tell("low %s", set_low == 1 ? "on" : set_low == 2 ? "off" : "auto"); greeted = 1; }
            else if (osd.menu && (osd.base != set_level || osd.cap != set_cap) && t - told > 1500 && edit != E_LIGHT) { set_level = osd.base; set_cap = osd.cap; dirty = 1; if (cols[0].it) setting_names(); sign = 0; }      /* changed with the volume buttons */
         }
         else if (!greeted && at > 4000) { greeted = 1; if (cold && set_level > 0) backlight(set_level >= 43 ? set_level * set_level / 43 + 23 : set_level + 23); }
         if (!access("/sys/block/mmcblk0", F_OK) || !access("/sys/block/mmcblk1", F_OK)) had_card = 1;
         if (!osd.there && had_card && access("/sys/block/mmcblk0", F_OK) && access("/sys/block/mmcblk1", F_OK)) { osd.card = 0; say = "Please insert the SD card, then switch the console off and on."; said = t; } else if (!osd.there) osd.card = 1;
         if (cols[0].it && (cur == 0 || osd.low != was_low)) setting_names();
         was_low = osd.low; if (dirty && !edit && osd.card && t - told > 3000) { dirty = 0; save_settings(); }
         if (t - saved_at > 300000 && osd.card) { saved_at = t; clock_save(0); }
      }
      if (b) { idle = t; if (snd.rest) snd.rest = 0; }      /* also with the charger in: the battery fills faster while the screen rests */
      if (snd.rest && mus && mus->pid && mus->on) snd.rest = 0;
      resting = osd.low || dimmed || t - idle > 15000;
      if (!snd.rest && at > ready && t - idle > (osd.low ? 8000u : 20000u) && !(mus && mus->pid && mus->on)) snd.rest = 1;      /* nothing to hear: the sound chip rests too */
      if (dimmed && b) { dimmed = 0; press = 0; tell("dim 0"); }
      else if (!dimmed && at > ready && t - idle > (osd.low ? 15000u : 40000u)) { dimmed = 1; tell("dim 1"); }
      if (!film_ms && at > ready && t - idle > (osd.low ? 120000u : 180000u)) { tell("dim 0"); dimmed = 0; edit = NONE; nap(drift, 0); held = 0xffff; idle = last = now_ms(); continue; }
      if (!osd.card) { press = 0; if (osd.there) { usleep(50000); continue; } }      /* nothing can be opened: the message says what to do */
      if (at < ready) { if (press && at > 200) { t0 = t - ready; } press = 0; }
      if (press) sign = calm = 0;      /* whatever it does, the picture is drawn again: in low power mode a page that opened stayed unseen for a second */
      { static int pair, both; if (b & START) pair = 1; else if (!(b & SELECT)) pair = 0; if (pair) press &= ~SELECT; if (both && !(b & (START | SELECT))) both = 0; if ((b & (START | SELECT)) == (START | SELECT)) both = 1; if (both) press &= ~START; }      /* Start + Select leaves a game: letting go of them unevenly is not Select */
      if (press & SELECT && adult && !(b & (L1 | L2 | R1 | R2))) { lock_again(); lock_marks(); adult = 0; say = "Adult Mode is off."; said = t; play(SND_BACK); press = 0; }
      if (parked.pid && !recalled && at > ready + 400 && (osd.there || at > ready + 2500))      /* the game that sleeps: said once, each time the menu opens. A blocked game is not named */
      {
         recalled = 1; if (osd.there) tell("toast pad|" RESUME "|%s", lock_keeps(parked.path) ? "" : simple(parked_name())); else { say = RESUME; said = t; }
      }
      if (press & START && parked.pid && !edit && at >= ready && !(b & (L1 | L2 | R1 | R2)))
      {
         if (lock_keeps(parked.path)) { int ok = lock_ask(drift, "Resume", parked.path); lock_marks(); held = 0xffff; sign = calm = osd_at = 0; idle = last = now_ms(); if (!ok) continue; }
         code = 15; continue;
      }
      if (first && at > ready + 300 && (greeted || at > ready + 2500) && !edit) { first = 0; letters_done(); if (tour(drift, 0)) { save_settings(); build_new(); } letters_ahead(); screen_fade(); held = 0xffff; sign = calm = 0; idle = last = now_ms(); continue; }
      c = &cols[cur];
      if (edit)
      {
         int by = press & (RIGHT | UP) ? 1 : press & (LEFT | DOWN) ? -1 : 0;
         if (edit == E_LIGHT && by) { int *lv = level_now(), to = *lv + by * 5; to -= to % 5; to = to < 5 ? 5 : to > 100 ? 100 : to; if (to != *lv) { *lv = to; if (set_level < set_cap && lv == &set_cap) set_level = to; play(SND_MOVE); told = t; dirty = 1; if (osd.there) tell("%s %d", lv == &set_cap ? "cap" : "light", to); else backlight(to >= 43 ? to * to / 43 + 23 : to + 23); } }
         if (edit == E_CLOCK) { if (press & RIGHT) { field = (field + 1) % 5; play(SND_MOVE); } else if (press & LEFT) { field = (field + 4) % 5; play(SND_MOVE); } else if (by) { clock_turn(by); play(SND_MOVE); } if (press & BTN_A) clock_set(); }
         if (press & (BTN_A | BTN_B)) { if (edit == E_LIGHT) { dirty = 0; save_settings(); } edit = NONE; play(SND_BACK); setting_names(); }
      }
      else if (sub_open && press & (BTN_B | LEFT)) { sub_show(0); play(SND_BACK); }
      else if (press & LEFT && cur > 0) { cur--; play(SND_SLIDE); } else if (press & RIGHT && cur < ncols - 1) { if (sub_open) sub_show(0); cur++; play(SND_SLIDE); }
      else if (press & UP) step(c, -1); else if (press & DOWN) step(c, 1); else if (press & L1) jump(c, -1); else if (press & R1) jump(c, 1);
      else if (press & BTN_Y && c->count && c->it[c->sel].act == PLAY)
      {
         char name[96]; int did; snprintf(name, sizeof(name), "%s", simple(title(&c->it[c->sel]))); did = fav_toggle(&c->it[c->sel]); play(did ? SND_OPEN : SND_BACK);
         if (osd.there) tell("toast heart|%s|%s", did > 0 ? "Added to favourites" : did ? "Favourites is full" : "Removed from favourites", name); else { say = did > 0 ? "Added to Favourites." : did ? "Favourites is full." : "Removed from Favourites."; said = t; press = 0; }
      }
      else if (press & BTN_A && c->count)
      {
         item_t *s = &c->it[c->sel];
         if (s->act == GUARD)
         {
            if (!lk.on) { say = "First set a passcode in the PC app: The card, Set passcode."; said = t; play(SND_BACK); continue; }
            if (lock_pass(drift, "Parental controls") && guard(drift)) { letters_done(); i = c->sel; build_new(); cur = 0; cur_at = 0; cols[0].sel = i; cols[0].at = i; letters_ahead(); }
            held = 0xffff; sign = calm = 0; osd_at = 0; idle = last = now_ms(); continue;
         }
         if (s->lock || ((s->act == STOCK || s->act == RETRO) && guarded())) { int asked = s->lock && lock_keeps(s->path), ok = lock_ask(drift, title(s), s->path); screen_fade(); lock_marks(); held = 0xffff; sign = calm = osd_at = 0; idle = last = now_ms(); if (!ok || asked) continue; }      /* the passcode only unblocks: what it was is seen first, and A opens it then. The other menus show the same folders */
         if (s->act == LIGHT) { if (set_level < 0) set_level = osd.there ? osd.base : 75; if (set_cap > set_level) set_cap = set_level; edit = E_LIGHT; play(SND_OPEN); } else if (s->act == TOUR || s->act == LANG)
         {
            letters_done(); if (tour(drift, s->act == LANG)) { int page = sub_open, row = c->sel; save_settings(); sub_show(0); build_new(); cur = 0; cur_at = 0; for (i = 0; i < cols[0].count; i++) if (cols[0].it[i].act == PAGE && cols[0].it[i].sys == page) cols[0].at = cols[0].sel = i; sub_show(page); cols[0].at = cols[0].sel = row; }
            letters_ahead(); screen_fade(); held = 0xffff; sign = calm = 0; idle = last = now_ms(); continue;
         } else if (s->act == CLOCK) { clock_open(); edit = E_CLOCK; play(SND_OPEN); } else if (s->act == CHECK) { clock_rate = processor_mhz(); edit = E_CHECK; play(SND_OPEN); }
         else if (s->act == LOWP) { set_low = (set_low + 1) % 3; play(SND_OPEN); tell("low %s", set_low == 1 ? "on" : set_low == 2 ? "off" : "auto"); }
         else if (s->act == PAGE) { sub_show(s->sys); play(SND_OPEN); continue; }
         else if (s->act == LUCKY)
         {
            int n = 0, r, k, shut = lock_shut(); for (i = first_sys; i < ncols - 1; i++) for (k = 0; k < cols[i].count; k++) n += !(shut && cols[i].it[k].lock);      /* not one with a padlock */
            if (n) { r = (int)(rand() / (RAND_MAX + 1.) * n); for (i = first_sys, k = 0; ; k++) { if (k == cols[i].count) { i++; k = -1; continue; } if (!(shut && cols[i].it[k].lock) && !r--) break; } r = k; cur = i; cols[i].sel = r; if (fabsf(cols[i].at - r) > 14) cols[i].at = r + (cols[i].at > r ? 14 : -14); play(SND_OPEN); }
         }
         if (s->act == THEME) { set_theme = (set_theme + 1) % THEMES; play(SND_OPEN); } else if (s->act == SOUND) { set_sound = !set_sound; play(SND_OPEN); } else if (s->act == INTRO) { set_intro = !set_intro; play(SND_OPEN); }
         else if (s->act == RETRO) code = 11; else if (s->act == STOCK) code = 12; else if (s->act == OFF) code = 13; else if (s->act == NAP) { nap(t, 1); held = 0xffff; last = now_ms(); continue; }
         else if (s->act == ORIENT) { screen_fade(); turned = !turned; ink_back = turned; turn_tell(); play(SND_OPEN); }
         else if (s->act == DETAIL) { set_fast = !set_fast; play(SND_OPEN); } else if (s->act == REC) { set_rec = (set_rec + 2) % 3;      /* best, balanced, poor */ play(SND_OPEN); } else if (s->act == RECSND) { set_recsnd = !set_recsnd; play(SND_OPEN); } else if (s->act == RESUME) { set_resume = !set_resume; play(SND_OPEN); } else if (s->act == PSX) { set_psx = !set_psx; play(SND_OPEN); } else if (s->act == ACHIEVE) { set_achieve = !set_achieve;      /* read by RetroArch (files/achieve) */ play(SND_OPEN); }
         else if (s->act == PLAY) { go = s; code = 10; } else if (s->act == MEDIA) { if (s->path) { go = s; code = 14; } else { say = s->note; said = t; press = 0; play(SND_BACK); } }
         if (s->act == THEME || s->act == SOUND || s->act == INTRO || s->act == DETAIL || s->act == REC || s->act == RECSND || s->act == RESUME || s->act == PSX || s->act == ACHIEVE || s->act == ORIENT || s->act == LOWP) { setting_names(); save_settings(); }
      }
      if (press) say = NULL;
      k = 1 - expf(-dt * 14); cur_at += (cur - cur_at) * k; if (fabsf(cur - cur_at) < .003f) cur_at = cur;
      c = &cols[cur]; c->at += (c->sel - c->at) * k; if (fabsf(c->sel - c->at) < .003f) c->at = c->sel;
      {      /* low power, dimmed, or no button for a while: the light stands still, and nothing is drawn while nothing changes */
         long s = (long)(time(NULL) / 60) * 10000 + osd.bat * 40 + osd.charge * 20 + osd.low * 10 + osd.rec * 7 + rare.busy * 5 + (say && t - said < 9000);
         if (!film_ms && resting && at > ready + 500 && !press && !edit && cur_at == cur && c->at == c->sel && s == sign) calm++; else calm = 0;
         sign = s; if (calm == 0) beat = t, checks = 0;
         if (calm > 3) { t_calm = t; if (checks < 3 && t - beat > 150 + checks * 1200 && title_lost(fb.mem + (size_t)W * H * ((fb.page + fb.pages - 1) % fb.pages), 2)) { calm = 0; lost++; } }
         if (calm > 3) { if (checks < 3 && t - beat > 150 + checks * 1200) { int bad = screen_check(); checks++; looks++; wrong += bad; if (bad && wrong == (uint32_t)bad) fprintf(stderr, "[front] still picture: %d pairs of points had not reached the screen\n", bad); } usleep(30000); continue; }
         if (!resting) drift += film_ms ? (uint32_t)film_ms : (uint32_t)(dt * 1000);
      }
      clock_gettime(CLOCK_MONOTONIC, &a); tries = 0;
 draw:
      set_light(boot && at < ready ? ease(at / 1300.f) : wave_on ? wave_light + (1 - wave_light) * clampf(in, 0, 1) : 1); if (film_ms || !resting || at < ready + 500) backdrop(film_ms ? t : drift, boot && at < ready ? clampf(at / 1700.f, 0, 1) : 1, wave_on ? .55f : 1 - .45f * clampf(in, 0, 1)); else backdrop_kept(drift, 1 - .45f * clampf(in, 0, 1));
      if (boot && at < ready + 300) { float off = 1 - ease((at - 2350.f) / 500); name_picture((.35f + .65f * ease((at - 300.f) / 900)) * off, .75f * ease((at - 500.f) / 700) * off * (.8f + .2f * sinf(at / 260.f))); }
      if (in > 0) { faint = edit ? .1f : 1; menu_picture(in); corner(in); build_sign(in); if (!edit) hints(in, say && t - said < 9000 ? say : NULL); window(); }
      if (in >= 1 && !edit && !film_ms && !rare.busy && tries < 3 && title_lost(fb.px, tries > 0)) { lost++; sign = 0; if (++tries < 3) goto draw; }      /* once more, before anyone sees it */
      clock_gettime(CLOCK_MONOTONIC, &z); spent = (z.tv_sec - a.tv_sec) * 1000000 + (z.tv_nsec - a.tv_nsec) / 1000; work += spent; if (spent > worst) worst = spent; frames++;
      screen_show(); if (!film_ms && at > ready + 500 && !press && cur_at == cur && c->at == c->sel) usleep(t - idle > 4000 ? 42000 : 12000);      /* nothing to follow: half the pictures will do, and later a quarter */
   }
   if (code == 10 && parked.pid && !strcmp(go->path, parked.path)) { char core[300]; snprintf(core, sizeof(core), "%s%s", second(go) ? "" : HOME "cores/", second(go) ? PSX2 : sys[go->sys].core); if (!strcmp(core, parked.core)) code = 15; }      /* the same game: go on with it. With the other emulator it starts anew */
   letters_done(); idle_note(); if (looks) fprintf(stderr, "[front] still pictures looked at %u times: %u pairs of points had not reached the screen\n", looks, wrong); fprintf(stderr, "[front] titles that were missing and drawn again: %d\n", lost);
   snd.rest = 0;
   if (code)
   {
      if (recalled) tell("hush " RESUME);      /* START means something else from here on */
      float light = code == 14 ? .75f : code == 10 || code == 11 || code == 15 ? .4f : 0; uint32_t ms = drift; const char *n = go ? go->title : code == 15 ? parked_name() : NULL;      /* the background stays until the next program has something to show */
      play(go || code == 15 ? SND_OPEN : SND_BACK); t0 = now_ms();
      for (;;)
      {
         float f = (now_ms() - t0) / 420.f; if (f > 1) f = 1;
         ms = film_ms ? now_ms() : drift + (now_ms() - t0); set_light(1 - (1 - light) * ease(f)); backdrop(ms, 1, .55f);
         if (f >= 1 && light && light < .5f) { FILE *h = fopen(PLATE, "w"); if (h) { if (fwrite(fb.px, W * H * 2, 1, h) == 1) wave_note(PLATE_AT, ms, light); fclose(h); } }      /* RetroArch puts this there when it ends */
         set_light(1);
         if (f < 1) { menu_picture(1 - f); corner(1 - f); }
         if (n) { int w; text_raw++; if (go && !named(go)) n = T(n); w = width(FONT_BIG, n); if (w > W - 80) w = W - 80; text(FONT_BIG, n, (W - w) / 2, H / 2 - 16, ease(f * 2 - 1) * .9f, W - 80); text_raw--; }
         screen_show(); if (f >= 1) break;
      }
      if (light) screen_stay(ms, light);
      if (go) { FILE *h = fopen("/tmp/front_run", "w"); if (h) { if (code == 14) fprintf(h, "%s\n%s\n", kinds[go->sys].kind, go->path); else { fprintf(h, "%s%s\n%s\n", second(go) ? "" : HOME "cores/", second(go) ? PSX2 : sys[go->sys].core, go->path); remember(go); } fclose(h); } else code = 1; }
      if (code == 15 && !go) { FILE *h = fopen("/tmp/front_run", "w"); if (h) { fprintf(h, "%s\n%s\n", parked.core, parked.path); fclose(h); } }      /* the message service reads this */
      if (code == 14) place_keep();
      if (code != 15) choices(code == 10); clock_save(code == 13 && !clock_guess); if (dirty) save_settings();
      if (go && code == 10) { long s = played_for(go->path); int l = lang_now; lang_now = 0;      /* the message service only has plain letters */ if (s >= 60) tell("toast pad|%s|%s played", simple(go->title), long_time(s)); else tell("toast pad|%s|Start + Select: saves and recording", simple(go->title)); lang_now = l; }
      if (code == 12 && music_there()) mus->cmd = MC_QUIT;      /* the original menu cannot play along */
      tell("menu 0");
   }
   fprintf(stderr, "[front] %d pictures, drawing %u us each, slowest %u us; sound late %d, reopened %d; leaving with %d\n", frames, frames ? work / frames : 0, worst, snd.late, snd.broken, code);
   sound_close(); return code;
}
