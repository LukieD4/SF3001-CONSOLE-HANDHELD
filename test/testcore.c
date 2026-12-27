/* Tiny libretro core for testing: a lopsided picture, a 440 Hz tone, reacts to A, supports save states. */
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "libretro.h"
#ifdef WIDE32
typedef uint32_t px; 
#define RGB(r,g,b) (((r)<<16)|((g)<<8)|(b))
#define FMT RETRO_PIXEL_FORMAT_XRGB8888
#else
typedef uint16_t px;
#define RGB(r,g,b) ((((r)>>3)<<11)|(((g)>>2)<<5)|((b)>>3))
#define FMT RETRO_PIXEL_FORMAT_RGB565
#endif
#define W 320
#define H 240
static px buf[W * H]; static uint32_t st[2]; /* frame, times A pressed */
static retro_environment_t env; static retro_video_refresh_t vid; static retro_audio_sample_batch_t aud; static retro_input_poll_t poll; static retro_input_state_t inp;
void retro_set_environment(retro_environment_t e) { bool y = true; env = e; e(RETRO_ENVIRONMENT_SET_SUPPORT_NO_GAME, &y); }
void retro_set_video_refresh(retro_video_refresh_t v) { vid = v; } void retro_set_audio_sample(retro_audio_sample_t a) {}
void retro_set_audio_sample_batch(retro_audio_sample_batch_t a) { aud = a; } void retro_set_input_poll(retro_input_poll_t p) { poll = p; } void retro_set_input_state(retro_input_state_t s) { inp = s; }
void retro_init(void) {} void retro_deinit(void) {} unsigned retro_api_version(void) { return RETRO_API_VERSION; }
void retro_get_system_info(struct retro_system_info *i) { memset(i, 0, sizeof(*i)); i->library_name = "SF3000 Test"; i->library_version = "1"; i->valid_extensions = "tst"; }
void retro_get_system_av_info(struct retro_system_av_info *i) { memset(i, 0, sizeof(*i)); i->geometry.base_width = i->geometry.max_width = W; i->geometry.base_height = i->geometry.max_height = H; i->geometry.aspect_ratio = 4.0f / 3; i->timing.fps = 60; i->timing.sample_rate = 44100; }
void retro_set_controller_port_device(unsigned p, unsigned d) {} void retro_reset(void) { memset(st, 0, sizeof(st)); }
void retro_run(void) {
   static bool was; poll(); bool a = inp(0, RETRO_DEVICE_JOYPAD, 0, RETRO_DEVICE_ID_JOYPAD_A); if (a && !was) { st[1]++; fprintf(stderr, "[core] A pressed, count %u\n", st[1]); } was = a;
   for (int y = 0; y < H; y++) for (int x = 0; x < W; x++) {
      px c = RGB(x * 255 / W, y * 255 / H, a ? 255 : 40);
      if (x < 80 && y < 60) c = RGB(255, 255, 255);                         /* white: top left  */
      if (x >= W - 40 && y < 30) c = RGB(255, 0, 0);                        /* red: top right   */
      if (x < 20 && y >= H - 60) c = RGB(0, 255, 0);                        /* green: bottom left */
      if (y > 110 && y < 130 && x > 100 && x < 100 + (int)st[1] * 24) c = RGB(255, 255, 0);  /* bar grows per press */
      if (x == 0 || y == 0 || x == W - 1 || y == H - 1) c = RGB(255, 0, 255); /* one-pixel frame */
      buf[y * W + x] = c; }
   vid(buf, W, H, W * sizeof(px));
   static int16_t s[735 * 2]; for (int i = 0; i < 735; i++) s[2*i] = s[2*i+1] = (int16_t)(8000 * sin(2 * M_PI * 440 * (st[0] * 735.0 + i) / 44100)); aud(s, 735); st[0]++; }
size_t retro_serialize_size(void) { return sizeof(st); } bool retro_serialize(void *d, size_t n) { memcpy(d, st, sizeof(st)); return true; } bool retro_unserialize(const void *d, size_t n) { memcpy(st, d, sizeof(st)); return true; }
void retro_cheat_reset(void) {} void retro_cheat_set(unsigned i, bool e, const char *c) {}
bool retro_load_game(const struct retro_game_info *g) { enum retro_pixel_format f = FMT; return env(RETRO_ENVIRONMENT_SET_PIXEL_FORMAT, &f); }
bool retro_load_game_special(unsigned t, const struct retro_game_info *g, size_t n) { return false; } void retro_unload_game(void) {}
unsigned retro_get_region(void) { return RETRO_REGION_NTSC; } void *retro_get_memory_data(unsigned i) { return NULL; } size_t retro_get_memory_size(unsigned i) { return 0; }
