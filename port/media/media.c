/* media : pictures, recordings, music, films and books for the SF3001 menu. Our own code; decoders: see third/ and the console's own libraries.
 *   media            reads /tmp/front_run: the kind (shots photos recs music movie book), then a file (may be empty; music: * = all, shuffled).
 *   media player FILE the music itself, in the background (player.c)
 * Leaves with 0 when closed, 3 when the file could not be opened. */
#include "ui.h"
#include "lists.h"
#include "lock.h"
#include <dlfcn.h>
#include <sys/msg.h>
#include <sys/wait.h>
#ifndef FBIOBLANK
#error linux/fb.h
#endif
static files_t list; static int at_file;
static uint16_t *plate;      /* the background, drawn once */
static const char *base_name(const char *p) { const char *s = strrchr(p, '/'); return s ? s + 1 : p; }
static char *title_of(const char *p, char *b, size_t n) { char *d; snprintf(b, n, "%s", base_name(p)); if ((d = strrchr(b, '.')) && strlen(d) < 6) *d = 0; return b; }
static void list_drop(int i) { free(list.f[i].path); memmove(list.f + i, list.f + i + 1, (--list.n - i) * sizeof(file_t)); }

/* ---- keys: pressed now, or held long enough to repeat */
static uint32_t key_held = 0xffff, key_next, key_down;
static uint32_t keys(uint32_t repeat)
{
   uint32_t t = now_ms(), b = buttons(), press = b & ~key_held; if (b != key_held) key_next = t + 380; else if (b & repeat && (int32_t)(t - key_next) >= 0) { press = b & repeat; key_next = t + 90; }
   key_held = key_down = b; return press;
}
/* ---- jobs every program loop has: the battery, the light, the card */
static uint32_t idle_at; static int dimmed;
static uint32_t upkeep(uint32_t press, int dims)      /* returns the press that is left for the program */
{
   static uint32_t at; uint32_t t = now_ms();
   if (!at || t - at > 400) { at = t | 1; osd_read(); if (osd.there && !osd.card) { press = 0; usleep(50000); } else if (!osd.there && access("/sys/block/mmcblk0", F_OK) && access("/sys/block/mmcblk1", F_OK) && !film_ms && getenv("CARD_WATCH")) stop = 1; }
   if (!idle_at || key_down) idle_at = t;
   if (dimmed && key_down) { dimmed = 0; tell("dim 0"); return 0; }
   if (dims && !dimmed && t - idle_at > (osd.low ? 30000u : 90000u)) { dimmed = 1; tell("dim 1"); }
   return press;
}
/* ---- where you were in films and books: "seconds or place <tab> file", newest first */
#define PLACES 200
static double place_get(const char *path, char *extra, size_t n) { char l[1000], *p; double v = -1; FILE *h = fopen(MINE "places.txt", "r"); if (extra) *extra = 0; if (!h) return -1; while (fgets(l, sizeof(l), h)) { l[strcspn(l, "\r\n")] = 0; if ((p = strchr(l, '\t')) && !strcmp(p + 1, path)) { char *q = strchr(l, ' '); v = atof(l); if (extra && q && q < p) { *p = 0; snprintf(extra, n, "%s", q + 1); } break; } } fclose(h); return v; }
static void place_set(const char *path, double v, const char *extra)      /* v < 0: finished, forget it */
{
   char l[1000], *p, *b = malloc(PLACES * 1000); size_t k = 0; int n = 0; FILE *h; if (!b) return; *b = 0;
   if (v >= 0) { k = snprintf(b, 1000, "%.4f %s\t%s\n", v, extra ? extra : "", path); n = 1; }
   if ((h = fopen(MINE "places.txt", "r"))) { while (n < PLACES && fgets(l, sizeof(l), h)) if ((p = strchr(l, '\t')) && (l[strcspn(l, "\r\n")] = 0, strcmp(p + 1, path))) { k += sprintf(b + k, "%s\n", l); n++; } fclose(h); }
   save_file("places.txt", b); free(b);
}
/* ---- parts of the picture */
/* The background of the menu stays while a program opens and closes: see screen_stay in ui.h */
static void scene(float dark) { set_light(dark); backdrop(wave_at, 1, .55f); if (plate) memcpy(plate, fb.px, W * H * 2); set_light(1); }
static void scene_put(void) { memcpy(fb.px, plate, W * H * 2); }
static void help(const char *s) { shade = .6f; text(FONT_SMALL, s, W - 24 - width(FONT_SMALL, s), H - 32, .6f, 0); shade = 0; }
static void heading(int icon, const char *a, const char *b) { stamp(icon + 1, 24, 12, 1); text(FONT_MID, a, 76, 20, 1, 360); if (b && *b) text(FONT_SMALL, b, 76 + width(FONT_MID, a) + 16, 24, .6f, 300); }
static const char *clocked(double s, char *b) { int t = s < 0 ? 0 : (int)s; if (t >= 3600) sprintf(b, "%d:%02d:%02d", t / 3600, t / 60 % 60, t % 60); else sprintf(b, "%d:%02d", t / 60, t % 60); return b; }
static void bar(int x, int y, int w, double part) { int k = (int)(w * clampf((float)part, 0, 1)); fill(x, y, w, 6, 3, .28f, WHITE_INK); if (k > 5) fill(x, y, k, 6, 3, 1, WHITE_INK); fill(x + k - 7, y - 4, 14, 14, 7, 1, WHITE_INK); }
static void wait_say(const char *s) { scene_put(); middle(FONT_MID, s, H / 2 - 14, .8f); screen_show(); screen_fade(); }
static void wait_open(const char *name) { int w; text_raw++; w = width(FONT_BIG, name); if (w > W - 80) w = W - 80; scene_put(); text(FONT_BIG, name, (W - w) / 2, H / 2 - 16, .9f, W - 80); text_raw--; middle(FONT_SMALL, "Opening...", H / 2 + 28, .6f); screen_show(); screen_fade(); }      /* the name stands where the menu left it */
static void scene_end(void) { if (!plate) return; screen_fade(); scene_put(); screen_show(); screen_stay(wave_at, wave_light); }

#include "img.c"
static int avi_still(const char *path, pic_t *p, double *length);
#include "thumbs.c"
#include "album.c"
#include "sound.c"
#include "avi.c"
#include "player.c"
#include "music.c"
#include "movie.c"
#include "text.c"
#include "book.c"
#include "pdf_core.c"
#include "pdf_draw.c"
#include "pdf_font.c"
#include "pdf_page.c"
#include "read.c"

int main(int argc, char **argv)
{
   char kind[16] = "", path[900] = "", note[64]; int i, code = 0; FILE *h;
   if (argc > 2 && !strcmp(argv[1], "player")) { signal(SIGTERM, on_signal); signal(SIGHUP, SIG_IGN); files_of(&list, kind_find("music")); lock_load(); lock_sift(&list); return list.n ? player(argv[2]) : 1; }
   if (!(h = fopen("/tmp/front_run", "r"))) return 1;
   if (fgets(kind, sizeof(kind), h) && fgets(path, sizeof(path), h)) path[strcspn(path, "\r\n")] = 0;
   kind[strcspn(kind, "\r\n")] = 0; fclose(h);
   if (getenv("FRONT_FILM")) film_ms = atoi(getenv("FRONT_FILM"));
   signal(SIGTERM, on_signal); signal(SIGINT, on_signal); signal(SIGHUP, on_signal);
   if ((h = fopen(MINE "settings.txt", "r"))) { while (fgets(note, sizeof(note), h)) { note[strcspn(note, "\r\n")] = 0; if (!strncmp(note, "lang=", 5)) lang_use(lang_find(note + 5)); if (!strncmp(note, "sound=", 6)) set_sound = note[6] != '0'; if (!strncmp(note, "theme=", 6)) for (i = 0; i < THEMES; i++) if (!strcmp(note + 6, themes[i].name)) set_theme = i; } fclose(h); }
   clock_guess = access("/tmp/clock_ok", F_OK) != 0; tables(); lang_letters(); fprintf(stderr, "[media] %s: %s\n", kind, path);
   turned_read(); turn_copy = 1; if (!screen_open() || !(plate = malloc(W * H * 2))) { fprintf(stderr, "[media] no screen: %s\n", strerror(errno)); return 1; }
   tell("menu 1"); osd_read(); lock_load(); if (!kind_find(kind)) return 1;
   files_of(&list, kind_find(kind)); for (i = 0; i < list.n; i++) if (!strcmp(list.f[i].path, path)) at_file = i;
   scene(wave_light = wave_on ? wave_light : .75f); screen_fade(); if (!list.n) { scene_end(); return 3; } music_there();
   if (!strcmp(kind, "shots") || !strcmp(kind, "photos") || !strcmp(kind, "recs")) { sound_open(); code = album(kind); }
   else if (!strcmp(kind, "music")) { sound_open(); code = music(path); }
   else if (!strcmp(kind, "movie")) code = movie(path);
   else if (!strcmp(kind, "book")) { if (mus && mus->pid) sound_open(); code = book(path); }
   else code = 1;
   scene_end(); if (dimmed) tell("dim 0");
   tell("menu 0"); sound_close(); fprintf(stderr, "[media] leaving with %d\n", code); return code;
}
