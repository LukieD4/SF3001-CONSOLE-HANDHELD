/* libretro.c : pcsx4all as a RetroArch core. Our own code, by LukieD4; to be used under the GPL (version 2 or later), like pcsx4all itself.
 * The emulator never returns by itself, so it runs on a stack of its own and steps aside after every PlayStation picture. */
#include "port.h"      /* first: it has its own idea of how long a path is */
char cheatsdir[PATH_MAX] = "/tmp";
#include <ucontext.h>
#include <sys/stat.h>
#include <unistd.h>
#include "psxcommon.h"
#include "r3000a.h"
#include "plugins.h"
#include "misc.h"
#include "cdriso.h"
#include "cheat.h"
#include "plugin_lib.h"
#include "gpu/gpulib/gpu.h"
#include "spu/spu_pcsxrearmed/spu_config.h"
#include "gpu/gpu_unai/gpu.h"
#include "libretro.h"
#include "spu/spu_pcsxrearmed/out.h"

static retro_environment_t env; static retro_video_refresh_t show; static retro_audio_sample_batch_t play; static retro_input_poll_t poll; static retro_input_state_t key;
static struct retro_log_callback logger;
#define SAY(...) do { if (logger.log) logger.log(RETRO_LOG_INFO, __VA_ARGS__); } while (0)

/* ---- what pcsx4all expects from its surroundings */
struct ps1_controller player_controller[2]; boolean use_speedup; struct pl_data_t pl_data;
static uint16_t dummy_screen[4], pads[2] = { 0xffff, 0xffff }; unsigned short *SCREEN = dummy_screen; int SCREEN_WIDTH = 320, SCREEN_HEIGHT = 240;
void CheckforCDROMid_applyhacks(void);
uint16_t pad_read(int n) { return pads[n]; }
void pad_update(void) {}
void video_flip(void) {}
void video_clear(void) {}
void port_printf(int x, int y, const char *t) { (void)x; (void)y; (void)t; }
unsigned get_ticks(void) { struct timespec t; clock_gettime(CLOCK_MONOTONIC, &t); return t.tv_sec * 1000000u + t.tv_nsec / 1000; }
void wait_ticks(unsigned s) { usleep(s); }
void update_window_size(int w, int h) { (void)w; (void)h; }
void pl_screenshot_160x120_rgb565(uint16_t *d) { memset(d, 0, 160 * 120 * 2); }
void pl_clear_screen(void) {}
void pl_clear_borders(void) {}
void pl_pause(void) {}
void pl_resume(void) {}
void pl_reset(void) { pl_data.fskip_advice = 0; pl_data.frameskip = Config.FrameSkip; pl_data.is_pal = Config.PsxType == PSXTYPE_PAL; gpulib_frameskip_prepare(Config.FrameSkip); }
void pl_init(void) { pl_reset(); gpulib_set_config(&gpulib_config); }

/* ---- sound: gathered during a picture, handed over after it */
static int16_t heard[2 * 8192]; static int heard_n;
static int out_yes(void) { return 0; }
static void out_no(void) {}
static int out_busy(void) { return 1; }
static void out_feed(void *b, int bytes) { int n = bytes / 4; if (n > 8192 - heard_n) n = 8192 - heard_n; if (n > 0) { memcpy(heard + heard_n * 2, b, n * 4); heard_n += n; } }
void out_register_libretro(struct out_driver *d) { d->name = "libretro"; d->init = out_yes; d->finish = out_no; d->busy = out_busy; d->feed = out_feed; }

/* ---- picture: the part of the PlayStation's picture memory that is on screen, as 16-bit red-green-blue */
static uint16_t pic[640 * 512] __attribute__((aligned(32))); static int pic_w = 320, pic_h = 240, pic_new;
int vout_init(void) { return 0; }
int vout_finish(void) { return 0; }
void vout_set_config(const struct gpulib_config_t *c) { (void)c; }
void vout_blank(void) { memset(pic, 0, pic_w * pic_h * 2); pic_new = 1; }
void vout_update(void)
{
   int w = gpu.screen.hres, h = gpu.screen.vres, tall = gpu.screen.h, y, x, top = 0, step = 1; unsigned at = gpu.screen.x + gpu.screen.y * 1024u; const uint16_t *vram = (const uint16_t *)gpu.vram;
   if (w <= 0 || h <= 0) return;
   if (w > 640) w = 640;
   if (h > 512) h = 512;
   if (tall > h) { at += (tall - h) / 2 * 1024; tall = h; } else top = (h - tall) / 2;
   if (gpu_unai_config_ext.ilace_force && !gpu.status.rgb24 && h <= 256) { step = 2; h /= 2; tall /= 2; top /= 2; if ((gpu.screen.y & 1) != 0) at -= 1024; }      /* half quality: only the drawn lines, the screen stretches them */
   if (w != pic_w || h != pic_h || top) { pic_w = w; pic_h = h; memset(pic, 0, w * h * 2); }
   for (y = 0; y < tall; y++, at += 1024 * step)
   {
      const uint16_t *s = vram + (at & (1024 * 512 - 1) & ~1u); uint16_t *d = pic + (top + y) * w;
      if (gpu.status.rgb24) { const uint8_t *b = (const uint8_t *)(vram + (at & (1024 * 512 - 1))); for (x = 0; x < w; x++, b += 3) d[x] = (b[0] & 0xf8) << 8 | (b[1] & 0xfc) << 3 | b[2] >> 3; }
      else if (!((uintptr_t)d & 3)) { const uint32_t *f = (const uint32_t *)s; uint32_t *t = (uint32_t *)d; for (x = 0; x < w; x += 2) { uint32_t c = *f++; *t++ = (c >> 10 & 0x001f001f) | (c << 1 & 0x07c007c0) | (c << 11 & 0xf800f800); } }
      else for (x = 0; x < w; x++) { unsigned c = s[x]; d[x] = (c >> 10 & 31) | (c << 1 & 0x7c0) | (c << 11 & 0xf800); }
   }
   pic_new = 1;
}

/* ---- the emulator's own stack */
#define STACK (512 * 1024)
static ucontext_t outside, inside; static char *stack; static int running, loaded; static char game[MAXPATHLEN];
void EmuUpdate(void) { swapcontext(&inside, &outside); }      /* called after every picture */
extern int softcalls;
static void life(void) { psxCpu->Execute(); }
static void born(void) { softcalls = 0; getcontext(&inside); inside.uc_stack.ss_sp = stack; inside.uc_stack.ss_size = STACK; inside.uc_link = &outside; makecontext(&inside, life, 0); running = 1; }
static int is_exe(void) { const char *e = strrchr(game, '.'); return e && !strcasecmp(e, ".exe"); }
static int start(void)
{
   psxReset(); if (is_exe()) return Load(game) != -1;
   if (CheckCdrom() == -1) { SAY("[pcsx4all] not a PlayStation disc\n"); return 0; }
   if (LoadCdrom() == -1) { SAY("[pcsx4all] the disc does not start\n"); return 0; }
   CheckforCDROMid_applyhacks(); return 1;
}

/* ---- settings */
static int skip_max = 3, skipped, late, late_known;
static const char *option(const char *k) { struct retro_variable v = { k, NULL }; return env(RETRO_ENVIRONMENT_GET_VARIABLE, &v) && v.value ? v.value : ""; }
static void on_buffer(bool active, unsigned full, bool dry) { (void)full; late_known = active; if (dry) late = 1; }
static void settings(void)
{
   static const struct retro_audio_buffer_status_callback cb = { on_buffer }; unsigned ms;
   Config.FrameSkip = !strcmp(option("pcsx4all_frameskip"), "off") ? 0 : -1; gpu_unai_config_ext.dithering = strcmp(option("pcsx4all_dithering"), "disabled") != 0; gpu_unai_config_ext.ilace_force = !strcmp(option("pcsx4all_half_quality"), "enabled");
   env(RETRO_ENVIRONMENT_SET_AUDIO_BUFFER_STATUS_CALLBACK, Config.FrameSkip ? (void *)&cb : NULL); ms = 64; env(RETRO_ENVIRONMENT_SET_MINIMUM_AUDIO_LATENCY, &ms);
}
void retro_set_environment(retro_environment_t e)
{
   static const struct retro_variable v[] = { { "pcsx4all_frameskip", "Skip pictures when it is slow; auto|off" }, { "pcsx4all_dithering", "Dithering; enabled|disabled" }, { "pcsx4all_half_quality", "Half quality; disabled|enabled" }, { NULL, NULL } };
   env = e; e(RETRO_ENVIRONMENT_SET_VARIABLES, (void *)v);
}
void retro_set_video_refresh(retro_video_refresh_t f) { show = f; }
void retro_set_audio_sample(retro_audio_sample_t f) { (void)f; }
void retro_set_audio_sample_batch(retro_audio_sample_batch_t f) { play = f; }
void retro_set_input_poll(retro_input_poll_t f) { poll = f; }
void retro_set_input_state(retro_input_state_t f) { key = f; }
unsigned retro_api_version(void) { return RETRO_API_VERSION; }
void retro_init(void) { env(RETRO_ENVIRONMENT_GET_LOG_INTERFACE, &logger); }
void retro_deinit(void) {}
void retro_set_controller_port_device(unsigned p, unsigned d) { (void)p; (void)d; }
void retro_get_system_info(struct retro_system_info *i) { memset(i, 0, sizeof(*i)); i->library_name = "pcsx4all"; i->library_version = "2.4 sf3000"; i->valid_extensions = "cue|bin|img|iso|pbp|exe"; i->need_fullpath = true; i->block_extract = true; }
void retro_get_system_av_info(struct retro_system_av_info *i)
{
   memset(i, 0, sizeof(*i)); i->geometry.base_width = 320; i->geometry.base_height = 240; i->geometry.max_width = 640; i->geometry.max_height = 512; i->geometry.aspect_ratio = 4.f / 3; i->timing.fps = Config.PsxType == PSXTYPE_PAL ? 50 : 60; i->timing.sample_rate = 44100;
}
bool retro_load_game(const struct retro_game_info *g)
{
   enum retro_pixel_format f = RETRO_PIXEL_FORMAT_RGB565; const char *dir = NULL, *b; char name[MAXPATHLEN], other[600]; struct stat st; int i;
   if (!g || !g->path || strlen(g->path) >= sizeof(game) || !env(RETRO_ENVIRONMENT_SET_PIXEL_FORMAT, &f)) return false;
   strcpy(game, g->path); b = strrchr(game, '/'); snprintf(name, sizeof(name), "%s", b ? b + 1 : game); if (strrchr(name, '.')) *strrchr(name, '.') = 0;
   env(RETRO_ENVIRONMENT_GET_SAVE_DIRECTORY, &dir); if (!dir) dir = "/tmp";
   snprintf(Config.Mcd1, sizeof(Config.Mcd1), "%s/%s.mcr", dir, name); snprintf(Config.Mcd2, sizeof(Config.Mcd2), "%s/card2.mcr", dir);
   if (stat(Config.Mcd1, &st))      /* the first time: a copy of the memory card the other emulator has for this game */
   {
      static char card[131072]; FILE *h; size_t n = 0; snprintf(other, sizeof(other), "%s/../PCSX-ReARMed/%s.srm", dir, name);
      if ((h = fopen(other, "rb"))) { n = fread(card, 1, sizeof(card), h); fclose(h); }
      if (n == sizeof(card) && (h = fopen(Config.Mcd1, "wb"))) { fwrite(card, 1, n, h); fclose(h); SAY("[pcsx4all] memory card copied from PCSX ReARMed\n"); }
   }
   strcpy(Config.PatchesDir, "/tmp"); strcpy(Config.BiosDir, "/tmp"); strcpy(Config.Bios, "none"); strcpy(Config.LastDir, "/tmp");
   Config.HLE = 1; Config.PsxAuto = 1; Config.Cpu = 0; Config.SpuUpdateFreq = SPU_UPDATE_FREQ_DEFAULT; Config.ForcedXAUpdates = FORCED_XA_UPDATES_DEFAULT; Config.FrameLimit = 0;
   spu_config.iHaveConfiguration = 1; spu_config.iVolume = 768; spu_config.iUseFixedUpdates = 1; spu_config.iTempo = 1;
   gpu_unai_config_ext.lighting = gpu_unai_config_ext.fast_lighting = gpu_unai_config_ext.blending = 1;
   for (i = 0; i < 2; i++) player_controller[i].id = 0x41;
   settings(); SetIsoFile(is_exe() ? NULL : game); if (psxInit() == -1) { SAY("[pcsx4all] no memory\n"); return false; }
   if (LoadPlugins() == -1) { SAY("[pcsx4all] the disc does not open\n"); return false; }
   pl_init(); stack = malloc(STACK); if (!stack || !start()) return false;
   born(); loaded = 1; SAY("[pcsx4all] running %s, memory at %p\n", CdromId, (void *)psxM); return true;
}
bool retro_load_game_special(unsigned t, const struct retro_game_info *g, size_t n) { (void)t; (void)g; (void)n; return false; }
void retro_unload_game(void) { if (!loaded) return; loaded = running = 0; ReleasePlugins(); psxShutdown(); free(stack); stack = NULL; }
void retro_reset(void) { if (start()) born(); }
void retro_run(void)
{
   static const uint8_t map[16] = { RETRO_DEVICE_ID_JOYPAD_SELECT, RETRO_DEVICE_ID_JOYPAD_L3, RETRO_DEVICE_ID_JOYPAD_R3, RETRO_DEVICE_ID_JOYPAD_START, RETRO_DEVICE_ID_JOYPAD_UP, RETRO_DEVICE_ID_JOYPAD_RIGHT, RETRO_DEVICE_ID_JOYPAD_DOWN, RETRO_DEVICE_ID_JOYPAD_LEFT,
      RETRO_DEVICE_ID_JOYPAD_L2, RETRO_DEVICE_ID_JOYPAD_R2, RETRO_DEVICE_ID_JOYPAD_L, RETRO_DEVICE_ID_JOYPAD_R, RETRO_DEVICE_ID_JOYPAD_X, RETRO_DEVICE_ID_JOYPAD_A, RETRO_DEVICE_ID_JOYPAD_B, RETRO_DEVICE_ID_JOYPAD_Y };
   bool changed = false; int i, p, n; if (env(RETRO_ENVIRONMENT_GET_VARIABLE_UPDATE, &changed) && changed) { settings(); pl_reset(); }
   poll(); for (p = 0; p < 2; p++) { unsigned b = 0; for (i = 0; i < 16; i++) if (key(p, RETRO_DEVICE_JOYPAD, 0, map[i])) b |= 1u << i; pads[p] = ~b; }
#ifdef TEST_LATE
   late = late_known = 1;      /* as if it were always too slow */
#endif
   if (late && late_known && skipped < skip_max) { pl_data.fskip_advice = 1; skipped++; } else { pl_data.fskip_advice = 0; skipped = 0; }
   late = 0; heard_n = pic_new = 0; if (running) swapcontext(&outside, &inside);
   for (i = 0; i < heard_n; i += n) { n = play(heard + i * 2, heard_n - i); if (n <= 0) break; }
   if (pic_new) { static int w, h; if (w != pic_w || h != pic_h) { struct retro_game_geometry g = { pic_w, pic_h, 640, 512, 4.f / 3 }; w = pic_w; h = pic_h; env(RETRO_ENVIRONMENT_SET_GEOMETRY, &g); } }
   show(pic_new ? pic : NULL, pic_w, pic_h, pic_w * 2);
}

/* ---- saved places: pcsx4all writes them as packed files; here they go straight to and from memory */
static struct { uint8_t *b; size_t at, room; } place;
static void *place_open(const char *n, boolean w) { (void)n; (void)w; place.at = 0; return &place; }
static int place_read(void *f, void *b, u32 n) { (void)f; if (n > place.room - place.at) return 0; memcpy(b, place.b + place.at, n); place.at += n; return n; }
static int place_write(void *f, const void *b, u32 n) { (void)f; if (n > place.room - place.at) return 0; memcpy(place.b + place.at, b, n); place.at += n; return n; }
static long place_seek(void *f, long o, int from) { size_t to = from == SEEK_SET ? o : from == SEEK_CUR ? place.at + o : place.room + o; (void)f; if (to > place.room) return -1; return place.at = to; }
static int place_close(void *f) { (void)f; return 0; }
static void place_use(void *b, size_t n) { place.b = b; place.room = n; place.at = 0; SaveFuncs.open = place_open; SaveFuncs.read = place_read; SaveFuncs.write = place_write; SaveFuncs.seek = place_seek; SaveFuncs.close = place_close; }
size_t retro_serialize_size(void) { return 5 * 1024 * 1024; }
#define MARK "SF3001-2"      /* the last 8 bytes. Places saved without it may have been taken inside a handler and would hang */
bool retro_serialize(void *d, size_t n)
{
   int more = 0; if (!loaded || n < retro_serialize_size()) return false;
   while ((softcalls || !psxRegs.writeok) && more < 60) { more++; pl_data.fskip_advice = 0; heard_n = 0; swapcontext(&outside, &inside); }      /* a handler is running: let it finish, usually one or two pictures */
   if (softcalls || !psxRegs.writeok) { SAY("[pcsx4all] no place to save here\n"); return false; }
   if (more) SAY("[pcsx4all] saved %d pictures later\n", more);
   place_use(d, n - 8); if (SaveState("memory")) { SAY("[pcsx4all] saving stopped at %u\n", (unsigned)place.at); return false; }
   memset(place.b + place.at, 0, n - place.at); memcpy((char *)d + n - 8, MARK, 8); return true;
}
bool retro_unserialize(const void *d, size_t n)
{
   if (!loaded || n < retro_serialize_size()) return false;
   if (memcmp((const char *)d + n - 8, MARK, 8)) { SAY("[pcsx4all] saved by an older build: not loaded, the game would hang\n"); return false; }
   place_use((void *)d, n - 8); if (LoadState("memory")) { SAY("[pcsx4all] loading stopped at %u\n", (unsigned)place.at); return false; }
   born(); return true;      /* what the emulator was doing before belongs to another moment */
}
void *retro_get_memory_data(unsigned id) { return id == RETRO_MEMORY_SYSTEM_RAM ? psxM : NULL; }
size_t retro_get_memory_size(unsigned id) { return id == RETRO_MEMORY_SYSTEM_RAM ? 0x200000 : 0; }
unsigned retro_get_region(void) { return Config.PsxType == PSXTYPE_PAL ? RETRO_REGION_PAL : RETRO_REGION_NTSC; }
void retro_cheat_reset(void) {}
void retro_cheat_set(unsigned i, bool on, const char *c) { (void)i; (void)on; (void)c; }
