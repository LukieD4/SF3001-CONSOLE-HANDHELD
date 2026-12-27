/* Colour test for the SF3000's screen, as a tiny libretro core. Content "16-bit.colour" or "32-bit.colour" picks the colour format.
 * Left/right or A changes the page. GNU GPL, version 3 or later. */
#include <stdio.h>
#include <string.h>
#include "libretro.h"
#define W 320
#define H 240
static retro_environment_t env; static retro_video_refresh_t vid; static retro_audio_sample_batch_t aud; static retro_input_poll_t poll; static retro_input_state_t inp;
static uint32_t deep[W * H]; static uint16_t flat[W * H]; static int page, is32, tick; static unsigned was;
static const char *names[] = { "all shades", "dark shades", "PlayStation shades", "same, dithered", "dark, dithered" };
#define PAGES 5
static const signed char dz[4][4] = { { -4, 0, -3, 1 }, { 2, -2, 3, -1 }, { -3, 1, -4, 0 }, { 3, -1, 2, -2 } }; /* the PlayStation's own dither pattern */
static void draw(void) {
   for (int y = 0; y < H; y++) for (int x = 0; x < W; x++) {
      int band = y / 60, v = x * 256 / W, c[3];                       /* bands: grey, red, green, blue */
      if (page == 1 || page == 4) v = x * 64 / W;                     /* darkest quarter, stretched */
      if (page >= 2) { if (page >= 3) v += dz[y & 3][x & 3]; v = v < 0 ? 0 : v > 255 ? 255 : v; v >>= 3; v = v << 3 | v >> 2; }
      for (int i = 0; i < 3; i++) c[i] = band == 0 || band == i + 1 ? v : 0;
      deep[y * W + x] = c[0] << 16 | c[1] << 8 | c[2];
      flat[y * W + x] = c[0] >> 3 << 11 | (page >= 2 ? c[1] >> 3 << 1 : c[1] >> 2) << 5 | c[2] >> 3; }  /* PlayStation pages: as the emulator converts them */
   for (int i = 0; i <= page; i++) for (int y = 5; y < 10; y++) for (int x = 6 + i * 9; x < 11 + i * 9; x++) { deep[y * W + x] = 0xFFFFFF; flat[y * W + x] = 0xFFFF; }   /* page number, as squares */
}
static void say(void) { char s[96]; snprintf(s, sizeof(s), "%s: %s  (%d of %d, A = next)", is32 ? "32-bit" : "16-bit", names[page], page + 1, PAGES); struct retro_message m = { s, 120 }; env(RETRO_ENVIRONMENT_SET_MESSAGE, &m); }
void retro_set_environment(retro_environment_t e) { env = e; } void retro_set_video_refresh(retro_video_refresh_t v) { vid = v; } void retro_set_audio_sample(retro_audio_sample_t a) {}
void retro_set_audio_sample_batch(retro_audio_sample_batch_t a) { aud = a; } void retro_set_input_poll(retro_input_poll_t p) { poll = p; } void retro_set_input_state(retro_input_state_t s) { inp = s; }
void retro_init(void) {} void retro_deinit(void) {} unsigned retro_api_version(void) { return RETRO_API_VERSION; }
void retro_get_system_info(struct retro_system_info *i) { memset(i, 0, sizeof(*i)); i->library_name = "SF3000 Colour Test"; i->library_version = "1"; i->valid_extensions = "colour"; i->need_fullpath = true; }
void retro_get_system_av_info(struct retro_system_av_info *i) { memset(i, 0, sizeof(*i)); i->geometry.base_width = i->geometry.max_width = W; i->geometry.base_height = i->geometry.max_height = H; i->geometry.aspect_ratio = 16.0f / 9; i->timing.fps = 60; i->timing.sample_rate = 48000; }
void retro_set_controller_port_device(unsigned p, unsigned d) {} void retro_reset(void) { page = 0; draw(); say(); }
void retro_run(void) {
   static int16_t quiet[800 * 2]; unsigned now = 0; poll();
   if (inp(0, RETRO_DEVICE_JOYPAD, 0, RETRO_DEVICE_ID_JOYPAD_B) || inp(0, RETRO_DEVICE_JOYPAD, 0, RETRO_DEVICE_ID_JOYPAD_RIGHT)) now |= 1;   /* B is the console's A */
   if (inp(0, RETRO_DEVICE_JOYPAD, 0, RETRO_DEVICE_ID_JOYPAD_LEFT)) now |= 2;
   if (now & ~was) { page = (page + (now & 2 ? PAGES - 1 : 1)) % PAGES; draw(); say(); } was = now;
   if (tick++ % 60 == 0) say();
   if (is32) vid(deep, W, H, W * 4); else vid(flat, W, H, W * 2);
   aud(quiet, 800); }
size_t retro_serialize_size(void) { return 0; } bool retro_serialize(void *d, size_t n) { return false; } bool retro_unserialize(const void *d, size_t n) { return false; }
void retro_cheat_reset(void) {} void retro_cheat_set(unsigned i, bool e, const char *c) {}
bool retro_load_game(const struct retro_game_info *g) { is32 = g && g->path && strstr(g->path, "32-bit"); page = 0; tick = 0; was = 1; draw(); enum retro_pixel_format f = is32 ? RETRO_PIXEL_FORMAT_XRGB8888 : RETRO_PIXEL_FORMAT_RGB565; return env(RETRO_ENVIRONMENT_SET_PIXEL_FORMAT, &f); }
bool retro_load_game_special(unsigned t, const struct retro_game_info *g, size_t n) { return false; } void retro_unload_game(void) {}
unsigned retro_get_region(void) { return RETRO_REGION_NTSC; } void *retro_get_memory_data(unsigned i) { return NULL; } size_t retro_get_memory_size(unsigned i) { return 0; }
