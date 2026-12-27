/* age.h : Parental controls: who may see what. Part of lock.h, shared by the menu and the media program. Our own code.
 *   menu/parental.txt  unlocked, child, teen or adult: chosen on the console, behind the passcode. No file: adult. No passcode: always unlocked
 *   menu/allowed.txt   games a parent has allowed on the console, one on a line, from the top of the card
 *   menu/flags.txt     anything but games: "LEVEL TAB PATH", written by the PC app only (pc/src/files.cpp). It wins over what the file says by itself (level.h)
 *   menu/ratings.txt   the list of game ratings, made by tools/ratings.py
 * Levels: 0 safe, 1 questionable, 2 explicit, -1 not known. Child sees 0, teen 0 and 1; above that is a padlock. Child: games of -1 are hidden. Anything else of -1 is for everyone. */
#define level_open(path) fopen(path, "re")
#define RATINGS MINE "ratings.txt"
#include "level.h"
enum { AGE_OPEN, AGE_CHILD, AGE_TEEN, AGE_ADULT };
static const char *const age_word[] = { "unlocked", "child", "teen", "adult" };
static int age; static char **fine; static int nfine, fine_room;
static struct { char *path; int level; } *flag; static int nflags, flags_bad;

static const char *on_card(const char *path) { return strncmp(path, CARD, sizeof(CARD) - 1) ? path : path + sizeof(CARD) - 1; }
static int fine_find(const char *path) { int i; path = on_card(path); for (i = 0; i < nfine; i++) if (!strcmp(fine[i], path)) return i; return -1; }
static void fine_add(const char *path) { if (nfine == fine_room) { void *q = realloc(fine, (fine_room = fine_room ? fine_room * 2 : 64) * sizeof(char *)); if (!q) return; fine = q; } if ((fine[nfine] = strdup(on_card(path)))) nfine++; }
__attribute__((unused)) static void fine_drop(int i) { free(fine[i]); fine[i] = fine[--nfine]; }
static int by_flag(const void *a, const void *b) { return strcasecmp(*(char *const *)a, *(char *const *)b); }      /* the card does not mind small or capital letters */
static int flag_find(const char *path)      /* what the PC app says about it, -1 nothing */
{
   int a = 0, b = nflags; path = on_card(path); if (flags_bad) return 2;      /* a damaged file is no way in */
   while (a < b) { int m = (a + b) / 2, r = strcasecmp(path, flag[m].path); if (!r) return flag[m].level; if (r < 0) b = m; else a = m + 1; }
   return -1;
}
static void flags_load(void)
{
   char l[1400]; int room = 0; FILE *h = fopen(MINE "flags.txt", "re"); while (nflags) free(flag[--nflags].path); free(flag); flag = NULL; flags_bad = !h && errno != ENOENT; if (!h) return;
   while (fgets(l, sizeof(l), h)) { l[strcspn(l, "\r\n")] = 0; if (*l < '0' || *l > '2' || l[1] != '\t' || !l[2]) continue; if (nflags == room) { void *q = realloc(flag, (room = room ? room * 2 : 64) * sizeof(*flag)); if (!q) break; flag = q; } if ((flag[nflags].path = strdup(l + 2))) flag[nflags++].level = *l - '0'; }
   fclose(h); if (nflags) qsort(flag, nflags, sizeof(*flag), by_flag);
}
static void age_load(int passcode)
{
   char l[1000]; int i; FILE *h; while (nfine) free(fine[--nfine]); age = AGE_OPEN; if (!passcode) return;
   if ((h = fopen(MINE "parental.txt", "r"))) { age = AGE_CHILD; if (fgets(l, sizeof(l), h)) { l[strcspn(l, "\r\n ")] = 0; for (i = 0; i < 4; i++) if (!strcmp(l, age_word[i])) age = i; } fclose(h); } else age = errno == ENOENT ? AGE_ADULT : AGE_CHILD;      /* a damaged file is no way in */
   if ((h = fopen(MINE "allowed.txt", "r"))) { while (fgets(l, sizeof(l), h)) { l[strcspn(l, "\r\n")] = 0; if (*l) fine_add(l); } fclose(h); }
   flags_load();
}
__attribute__((unused)) static int age_game(const char *path, const char *sys)
{
   const char *f = strrchr(path, '/'), *d, *q; int v; if (lock_marked(on_card(path))) return 2; f = f ? f + 1 : path; d = strrchr(f, '.');
   if ((v = age_name(f, d ? (int)(d - f) : (int)strlen(f), sys)) >= 0 || f - 1 <= on_card(path)) return v;
   for (q = f - 1; q > on_card(path) && q[-1] != '/'; ) q--;
   return q > on_card(path) ? age_name(q, (int)(f - 1 - q), sys) : -1;      /* a folder of its own: "Silent Hill/disc.cue" */
}
static int age_over(int level) { return age && level > (age == AGE_CHILD ? 0 : 1); }
__attribute__((unused)) static int age_hides(const char *path, int level) { return age == AGE_CHILD && level < 0 && fine_find(path) < 0; }
static int age_file(const char *path) { int v = flag_find(path); return v >= 0 ? v : level_own(path, on_card(path)); }      /* the level of anything but a game */
