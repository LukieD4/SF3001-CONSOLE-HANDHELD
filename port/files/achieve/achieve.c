/* Achievements without a network. Our own code around rcheevos (MIT, by RetroAchievements.org), which decides when one is earned.
 * rcheevos asks its host to talk to the server. Here the answers come from the card instead, in HOME/achievements:
 *   games.txt   a line for each game: NUMBER, a tab, the path of the game
 *   NUMBER.json the server's own answer for that game (which achievements there are), put there by a PC
 *   got.txt     what was earned: game, achievement, time. The PC can read it later
 * Without games.txt, for a game that is not in it, or with "Achievements" off in our menu, nothing runs at all.
 * RetroArch calls it from runloop.c (see port/apply.py). */
#include <fcntl.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <time.h>
#include <unistd.h>
#include "rc_client.h"
#include "rc_consoles.h"
#include "achieve.h"
static rc_client_t *cl; static const uint8_t *ram; static size_t ram_n; static unsigned game; static char home[300];
static void (*note)(const char *f, ...);
static struct { unsigned n, us, worst; } cost; static unsigned bad_reads;
static unsigned clock_us(void) { struct timespec t; clock_gettime(CLOCK_MONOTONIC, &t); return t.tv_sec * 1000000u + t.tv_nsec / 1000; }
static uint32_t memory(uint32_t at, uint8_t *b, uint32_t n, rc_client_t *c) { (void)c; if (at + (uint64_t)n > ram_n) { bad_reads++; return 0; } memcpy(b, ram + at, n); return n; }
static char *whole(const char *name, size_t *n)
{
   char p[600], *b = NULL; long z; FILE *h; snprintf(p, sizeof(p), "%s/%s", home, name); *n = 0; if (!(h = fopen(p, "rb"))) return NULL;
   if (!fseek(h, 0, SEEK_END) && (z = ftell(h)) >= 0 && z < 8 << 20 && !fseek(h, 0, SEEK_SET) && (b = malloc(z + 1))) { *n = fread(b, 1, z, h); b[*n] = 0; } fclose(h); return b;
}
static void plain(char *to, size_t n, const char *s)      /* the console's floating message has plain letters only, and | separates its parts */
{
   static const char base[] = "AAAAAAACEEEEIIIIDNOOOOOxOUUUUYTsaaaaaaaceeeeiiiidnooooo/ouuuuyty"; const unsigned char *u = (const unsigned char *)s; size_t k = 0;
   while (*u && k + 1 < n) { unsigned c = *u++; if (c == 0xc3 && *u >= 0x80 && *u < 0xc0) c = (unsigned char)base[*u++ - 0x80]; else if (c >= 0x80) { while ((*u & 0xc0) == 0x80) u++; c = ' '; } to[k++] = c == '|' ? '/' : c < 32 ? ' ' : c; } to[k] = 0;
}
static void tell(const char *title, const char *small)
{
   char b[260], p[90], q[90]; int n, d = open("/tmp/osd", O_WRONLY | O_NONBLOCK); if (d < 0) return;
   plain(p, sizeof(p), title); plain(q, sizeof(q), small); n = snprintf(b, sizeof(b), "toast heart|%s|%s\n", p, q); if (write(d, b, n) != n) {} close(d);
}
static int keep(unsigned id)      /* on the card before anybody is told */
{
   char p[600], l[80]; int d, n, ok; snprintf(p, sizeof(p), "%s/got.txt", home); n = snprintf(l, sizeof(l), "%u %u %ld\n", game, id, (long)time(NULL)); if ((d = open(p, O_WRONLY | O_CREAT | O_APPEND, 0666)) < 0) return 0;
   ok = write(d, l, n) == n; ok &= !fsync(d); close(d); return ok;
}
static void server(const rc_api_request_t *q, rc_client_server_callback_t done, void *data, rc_client_t *c)      /* stands in for the network */
{
   rc_api_server_response_t a; char r[32] = "", *b = NULL, name[32]; const char *p = q->post_data ? q->post_data : "", *v; size_t n = 0; (void)c;
   memset(&a, 0, sizeof(a)); a.http_status_code = 200; if ((v = strstr(p, "r=")) && (v == p || v[-1] == '&')) sscanf(v + 2, "%31[a-z0-9]", r);
   if (!strcmp(r, "login2")) b = strdup("{\"Success\":true,\"User\":\"SF3001\",\"Token\":\"none\",\"Score\":0}");
   else if (!strcmp(r, "achievementsets")) { snprintf(name, sizeof(name), "%u.json", game); b = whole(name, &n); }
   else if (!strcmp(r, "startsession"))      /* what is earned already does not come again */
   {
      size_t z, at; char *g = whole("got.txt", &z), *l, *s = NULL; unsigned gm, id; long w; if (!(b = malloc(z * 3 + 100))) { free(g); return; } at = sprintf(b, "{\"Success\":true,\"Unlocks\":[");
      for (l = g ? strtok_r(g, "\n", &s) : NULL; l; l = strtok_r(NULL, "\n", &s)) if (sscanf(l, "%u %u %ld", &gm, &id, &w) == 3 && gm == game) at += sprintf(b + at, "%s{\"ID\":%u,\"When\":%ld}", b[at - 1] == '[' ? "" : ",", id, w > 0 ? w : 0);
      sprintf(b + at, "],\"HardcoreUnlocks\":[],\"ServerNow\":%ld}", (long)time(NULL)); free(g);
   }
   else if (!strcmp(r, "awardachievement"))
   {
      unsigned id = (v = strstr(p, "&a=")) ? strtoul(v + 3, NULL, 10) : 0, t = clock_us(); int ok = keep(id); note("[achieve] %u earned, %s in %u us\n", id, ok ? "on the card" : "NOT WRITTEN", clock_us() - t);
      if (ok && (b = malloc(100))) sprintf(b, "{\"Success\":true,\"AchievementID\":%u,\"Score\":0,\"SoftcoreScore\":0}", id);
   }
   else b = strdup("{\"Success\":true}");
   if (!b) { a.http_status_code = RC_API_SERVER_RESPONSE_CLIENT_ERROR; b = strdup(""); }
   a.body = b; a.body_length = strlen(b); done(&a, data); free(b);
}
static void event(const rc_client_event_t *e, rc_client_t *c)
{
   (void)c; if (e->type == RC_CLIENT_EVENT_ACHIEVEMENT_TRIGGERED) { char s[100]; snprintf(s, sizeof(s), "Achievement, %u points", e->achievement->points); note("[achieve] \"%s\"\n", e->achievement->title); tell(e->achievement->title, s); }
}
static void said(const char *m, const rc_client_t *c) { (void)c; note("[achieve] %s\n", m); }
static void loaded(int r, const char *m, rc_client_t *c, void *x) { (void)c; (void)x; if (r != RC_OK) note("[achieve] not loaded: %s\n", m ? m : "?"); }
static void ready(int r, const char *m, rc_client_t *c, void *x) { (void)c; (void)x; if (r != RC_OK) note("[achieve] no user: %s\n", m ? m : "?"); }
void achieve_close(void)
{
   if (!cl) return; if (cost.n) note("[achieve] %u pictures, %u.%03u ms each, worst %u.%03u\n", cost.n, cost.us / cost.n / 1000, cost.us / cost.n % 1000, cost.worst / 1000, cost.worst % 1000);
   rc_client_destroy(cl); cl = NULL;
}
void achieve_open(const char *path, const void *memory_, size_t n, const char *folder, void (*log)(const char *f, ...))
{
   size_t z; char *g, *l, *s = NULL, *t; unsigned a = clock_us(); achieve_close(); note = log; ram = memory_; ram_n = n; game = 0; bad_reads = 0; memset(&cost, 0, sizeof(cost)); if (!path || !ram || !n) return;
   snprintf(home, sizeof(home), "%s/achievements", folder); if (!(g = whole("games.txt", &z))) return;
   for (l = strtok_r(g, "\r\n", &s); l; l = strtok_r(NULL, "\r\n", &s)) if ((t = strchr(l, '\t')) && (!strcasecmp(t + 1, path) || !strcmp(t + 1, "*"))) { game = strtoul(l, NULL, 10); break; }
   free(g); if (!game || !(cl = rc_client_create(memory, server))) return;
   rc_client_enable_logging(cl, RC_CLIENT_LOG_LEVEL_WARN, said); rc_client_set_event_handler(cl, event); rc_client_set_hardcore_enabled(cl, 0); rc_client_begin_login_with_token(cl, "SF3001", "none", ready, NULL);
   rc_client_begin_load_game(cl, "00000000000000000000000000000000", loaded, NULL);
   if (!rc_client_is_game_loaded(cl)) { achieve_close(); return; }
   { rc_client_user_game_summary_t u; char l_[60]; rc_client_get_user_game_summary(cl, &u); note("[achieve] game %u, %u achievements, %u earned, %u cannot work here; ready in %u us\n", game, u.num_core_achievements, u.num_unlocked_achievements, u.num_unsupported_achievements, clock_us() - a);
     snprintf(l_, sizeof(l_), "%u of %u achievements", u.num_unlocked_achievements, u.num_core_achievements); if (u.num_core_achievements) tell(rc_client_get_game_info(cl)->title, l_); }
}
void achieve_frame(void)
{
   unsigned a, t; if (!cl) return; a = clock_us(); rc_client_do_frame(cl); t = clock_us() - a; cost.n++; cost.us += t; if (t > cost.worst) cost.worst = t;
   if (cost.n == 1800) { note("[achieve] cost: %u.%03u ms a picture, worst %u.%03u\n", cost.us / 1800 / 1000, cost.us / 1800 % 1000, cost.worst / 1000, cost.worst % 1000); memset(&cost, 0, sizeof(cost)); }
}
void achieve_reset(void) { if (cl) rc_client_reset(cl); }
void achieve_jumped(void) { if (cl) rc_client_deserialize_progress(cl, NULL); }      /* a saved place was loaded: counters start again, so that a jump earns nothing */
size_t achieve_size(void) { return cl ? rc_client_progress_size(cl) : 0; }
int achieve_save(void *b, size_t n) { return cl && rc_client_serialize_progress_sized(cl, b, n) == RC_OK; }
int achieve_load(const void *b, size_t n) { return cl && rc_client_deserialize_progress_sized(cl, b, n) == RC_OK; }
static void to_log(const char *f, ...) { va_list a; va_start(a, f); vfprintf(stderr, f, a); va_end(a); }
void achieve_game(const char *path, const void *memory_, size_t n)      /* for RetroArch: HOME is its folder on the card, our menu keeps its settings there */
{
   const char *h = getenv("HOME"); char p[400], l[96]; FILE *f; int on = 1; achieve_close(); if (!h) return;
   snprintf(p, sizeof(p), "%s/menu/settings.txt", h); if ((f = fopen(p, "r"))) { while (fgets(l, sizeof(l), f)) if (!strncmp(l, "achieve=", 8)) on = l[8] != '0'; fclose(f); }
   if (on) achieve_open(path, memory_, n, h, to_log); else to_log("[achieve] switched off\n");
}
