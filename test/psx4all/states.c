/* states.c CORE GAME save|load FILE AT FRAMES : a tiny front end. save: runs, stores its state after picture AT and goes on. load: starts afresh, loads the state after 5 pictures, goes on.
 * Prints one line per picture: number, fingerprint of the picture, of the sound, microseconds. The two runs should print the same from there on. */
#include <dlfcn.h>
#include <unistd.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include "libretro.h"
static uint32_t pic, snd; static int drawn, sound_n, press;
static uint32_t mix(uint32_t h, const void *b, size_t n) { const uint8_t *p = b; while (n--) h = (h ^ *p++) * 16777619u; return h; }
static void say(enum retro_log_level l, const char *f, ...) { va_list a; (void)l; va_start(a, f); vfprintf(stderr, f, a); va_end(a); }
static bool env(unsigned c, void *d)
{
   if (c == RETRO_ENVIRONMENT_GET_LOG_INTERFACE) { ((struct retro_log_callback *)d)->log = say; return true; }
   if (c == RETRO_ENVIRONMENT_GET_SAVE_DIRECTORY) { *(const char **)d = "/tmp"; return true; }
   if (c == RETRO_ENVIRONMENT_GET_VARIABLE) { struct retro_variable *v = d; v->value = strstr(v->key, "frameskip") ? "off" : NULL; return v->value != NULL; }
   return c == RETRO_ENVIRONMENT_SET_PIXEL_FORMAT;
}
static void video(const void *b, unsigned w, unsigned h, size_t p) { unsigned y; drawn = b != NULL; if (b) for (pic = 2166136261u, y = 0; y < h; y++) pic = mix(pic, (const char *)b + y * p, w * 2); }
static size_t audio(const int16_t *b, size_t n) { snd = mix(snd, b, n * 4); sound_n += n; return n; }
static void poll(void) {}
static int16_t key(unsigned p, unsigned d, unsigned i, unsigned id) { (void)d; (void)i; return !p && press && id == RETRO_DEVICE_ID_JOYPAD_RIGHT; }
int main(int c, char **v)
{
   void *l = dlopen(v[1], RTLD_NOW); struct retro_game_info g = { v[2], NULL, 0, NULL }; int i, at, n, load; FILE *f; size_t z; char *b; if (c < 7 || !l) { fprintf(stderr, "%s\n", l ? "arguments" : dlerror()); return 1; }
#define F(name) __typeof__(name) *p_##name = (__typeof__(name) *)dlsym(l, #name)
   F(retro_set_environment); F(retro_set_video_refresh); F(retro_set_audio_sample_batch); F(retro_set_input_poll); F(retro_set_input_state); F(retro_init); F(retro_load_game); F(retro_run); F(retro_serialize); F(retro_unserialize); F(retro_serialize_size);
   p_retro_set_environment(env); p_retro_set_video_refresh(video); p_retro_set_audio_sample_batch(audio); p_retro_set_input_poll(poll); p_retro_set_input_state(key); p_retro_init(); if (!p_retro_load_game(&g)) return 2;
   load = !strcmp(v[3], "load"); at = atoi(v[5]); n = atoi(v[6]); z = p_retro_serialize_size(); b = calloc(1, z);
   if (!strcmp(v[3], "often"))      /* saves every 7 pictures, loads the last one every 25; or FILE once, if there is one */
   {
      int ok = 0, bad = 0, still = 0, longest = 0, loads = 0, worst = 0; uint32_t was = 0; f = fopen(v[4], "rb"); if (f) { fseek(f, 0, SEEK_END); long q = ftell(f); fseek(f, q > (long)z ? 16 : 0, SEEK_SET); if (fread(b, 1, z, f) != z) return 3; fclose(f); }
      for (i = 1; i <= n; i++)
      {
         struct timespec s, e; press = i % 60 < 20; p_retro_run(); if (pic == was) { if (++still > longest) longest = still; } else still = 0; was = pic; if (i < 100) continue;
         if (f) { if (i == 100) printf("FILE loaded: %d\n", p_retro_unserialize(b, z)); continue; }
         if (i % 7 == 0) { clock_gettime(CLOCK_MONOTONIC, &s); if (p_retro_serialize(b, z)) ok++; else bad++; clock_gettime(CLOCK_MONOTONIC, &e); int us = (e.tv_sec - s.tv_sec) * 1000000 + (e.tv_nsec - s.tv_nsec) / 1000; if (us > worst) worst = us; }
         if (i % 25 == 0) loads += p_retro_unserialize(b, z);
      }
      printf("%d saved, %d refused, %d loaded; longest standstill %d pictures; slowest save %d us\n", ok, bad, loads, longest, worst); fflush(stdout); _exit(0);
   }
   for (i = 1; i <= n; i++)
   {
      struct timespec s, e; press = i % 60 < 20; drawn = sound_n = 0; snd = 2166136261u; clock_gettime(CLOCK_MONOTONIC, &s); p_retro_run(); clock_gettime(CLOCK_MONOTONIC, &e); printf("%d %08x%s %08x/%d %ld\n", i, pic, drawn ? "" : "-", snd, sound_n, (e.tv_sec - s.tv_sec) * 1000000 + (e.tv_nsec - s.tv_nsec) / 1000);
      if (load && i == 5) { f = fopen(v[4], "rb"); if (!f || fread(b, 1, z, f) != z) return 3; fclose(f); printf("load %d\n", p_retro_unserialize(b, z)); i = at; }
      if (!load && i == at) { printf("save %d\n", p_retro_serialize(b, z)); f = fopen(v[4], "wb"); fwrite(b, 1, z, f); fclose(f); }
   }
   fflush(stdout); _exit(0);
}
