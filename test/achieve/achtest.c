/* achtest.c CORE GAME PICTURES WORDS... : a tiny front end around port/achieve/achieve.c.
 * WORDS: save:N, load:N (state after picture N, with the counters), jump:N (state without them), reset:N, again:N (closes and opens as the next start would), only:N (no game: the check alone, N times, memory full of changing numbers) */
#include <dlfcn.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <unistd.h>
#include "libretro.h"
#include "achieve.h"
static int i;
static void note(const char *f, ...) { va_list a; printf("%5d ", i); va_start(a, f); vprintf(f, a); va_end(a); }
static void say(enum retro_log_level l, const char *f, ...) { (void)l; (void)f; }
static bool env(unsigned c, void *d) { if (c == RETRO_ENVIRONMENT_GET_LOG_INTERFACE) { ((struct retro_log_callback *)d)->log = say; return true; } if (c == RETRO_ENVIRONMENT_GET_SAVE_DIRECTORY) { *(const char **)d = "/tmp"; return true; } return c == RETRO_ENVIRONMENT_SET_PIXEL_FORMAT; }
static unsigned pic; static void video(const void *b, unsigned w, unsigned h, size_t p) { unsigned x, y; if (b && getenv("LOOK")) for (pic = y = 0; y < h; y++) for (x = 0; x < w; x++) pic = pic * 31 + ((const unsigned short *)((const char *)b + y * p))[x]; }
static size_t audio(const int16_t *b, size_t n) { (void)b; return n; }
static void poll(void) {} static int16_t key(unsigned p, unsigned d, unsigned x, unsigned id) { (void)p; (void)d; (void)x; (void)id; return 0; }
int main(int c, char **v)
{
   int n = atoi(v[3]), k, w; void *l; struct retro_game_info g = { v[2], NULL, 0, NULL }; size_t z, az = 0; char *b, a[65536]; setvbuf(stdout, NULL, _IOLBF, 0);
   if (c > 4 && !strncmp(v[4], "only:", 5))
   {
      static uint32_t m[0x200000 / 4]; uint32_t r = 1; unsigned x; for (x = 0; x < 0x200000 / 4; x++) m[x] = 0x80000000u | (x * 2654435761u >> 11 & 0x1ffffc);      /* all of it could be pointers */
      n = atoi(v[4] + 5); achieve_open(v[2], m, sizeof(m), "/", note); for (i = 1; i <= n; i++) { for (x = 0; x < 200; x++) { r = r * 1103515245u + 12345u; m[r >> 13 & 0x7ffff] ^= r & 0xfc; } achieve_frame(); } achieve_close(); return 0;
   }
   if (!(l = dlopen(v[1], RTLD_NOW))) { puts(dlerror()); return 1; }
#define F(name) __typeof__(name) *p_##name = (__typeof__(name) *)dlsym(l, #name)
   F(retro_set_environment); F(retro_set_video_refresh); F(retro_set_audio_sample_batch); F(retro_set_input_poll); F(retro_set_input_state); F(retro_init); F(retro_load_game); F(retro_run); F(retro_serialize); F(retro_unserialize); F(retro_serialize_size); F(retro_get_memory_data); F(retro_get_memory_size); F(retro_reset);
   p_retro_set_environment(env); p_retro_set_video_refresh(video); p_retro_set_audio_sample_batch(audio); p_retro_set_input_poll(poll); p_retro_set_input_state(key); p_retro_init(); if (!p_retro_load_game(&g)) return 2;
   z = p_retro_serialize_size(); b = malloc(z); achieve_open(v[2], p_retro_get_memory_data(2), p_retro_get_memory_size(2), "/", note);
   for (i = 1; i <= n; i++)
   {
      p_retro_run(); achieve_frame(); if (getenv("LOOK") && i % 100 == 0) { const char *m = p_retro_get_memory_data(2); unsigned x, s = 0, a = strtoul(getenv("LOOK"), NULL, 16) & 0x1fffff; for (x = 0; x < 0x200000; x += 4) s += *(const unsigned *)(m + x) != 0; note("memory %p, counter %u, %u words in use, picture %08x\n", m, *(const unsigned *)(m + a), s, pic); }
      for (k = 4; k < c; k++)
      {
         char *q = strchr(v[k], ':'); if (!q || atoi(q + 1) != i) continue; w = v[k][0];
         if (w == 's') { int ok = p_retro_serialize(b, z); az = achieve_size(); note("saved %d, counters %u bytes %d\n", ok, (unsigned)az, az <= sizeof(a) && achieve_save(a, az)); }
         if (w == 'l') note("loaded %d, counters %d\n", p_retro_unserialize(b, z), achieve_load(a, az));
         if (w == 'j') { note("jumped %d\n", p_retro_unserialize(b, z)); achieve_jumped(); }
         if (w == 'r') { p_retro_reset(); achieve_reset(); note("reset\n"); }
         if (w == 'a') { achieve_close(); achieve_open(v[2], p_retro_get_memory_data(2), p_retro_get_memory_size(2), "/", note); }
      }
   }
   if (getenv("FIND"))      /* which words keep changing? */
   {
      const unsigned *m = p_retro_get_memory_data(2); static unsigned was[0x80000]; static unsigned char up[0x80000]; unsigned x; memcpy(was, m, sizeof(was));
      for (w = 0; w < 100; w++) { p_retro_run(); for (x = 0; x < 0x80000; x++) { if (m[x] != was[x]) up[x]++; was[x] = m[x]; } } for (x = 0; x < 0x80000; x++) if (up[x] > 45) printf("counts %x %u %u\n", x * 4, up[x], m[x]);
   }
   achieve_close(); fflush(stdout); _exit(0);
}
