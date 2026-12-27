/*  RetroArch - A frontend for libretro.
 *  SF3000 (HiChip HC16xx) framebuffer video driver.
 *
 *  RetroArch is free software: you can redistribute it and/or modify it under the terms
 *  of the GNU General Public License as published by the Free Software Found-
 *  ation, either version 3 of the License, or (at your option) any later version.
 *
 *  Framebuffer ioctl numbers were learned from DataFrogSF3000-SDK (MIT licence).
 *
 *  The panel is mounted on its side: /dev/fb0 is 480 wide x 854 tall and the
 *  picture has to be turned a quarter turn. Scaling and turning are done in one
 *  pass, straight into the back buffer:
 *     90 (default, clockwise): fb[x][479 - y] = picture(x, y)
 *     270:                     fb[853 - x][y] = picture(x, y)
 *  Set SF3000_ROTATE=270 (or 0 for no turn) in the environment to override.
 *
 *  Games are written at their own small size and the display hardware enlarges
 *  them, which saves most of the copying. RetroArch's "Bilinear Filtering"
 *  setting turns that off. The menu never uses it, so it is always readable.
 */

#include <stdlib.h>
#include <string.h>
#include <stdint.h>
#include <unistd.h>
#include <fcntl.h>
#include <sys/ioctl.h>
#include <sys/mman.h>
#include <linux/fb.h>
#if defined(__mips__)
#include <sys/cachectl.h>
#endif

#include <retro_miscellaneous.h>
#include <string/stdstring.h>
#include <encodings/utf.h>
#include <features/features_cpu.h>

#include "../../configuration.h"
#include "../../driver.h"
#include "../../frontend/frontend_driver.h"
#include "../../retroarch.h"
#include "../../verbosity.h"
#include "../drivers_font_renderer/bitmap.h"

#ifdef HAVE_MENU
#include "../../menu/menu_driver.h"
#endif

#include "sf3000_prof.h"

#define SF3000_W              854
#define SF3000_H              480
#define SF3000_MAX_PAGES      3
#define SF3000_MENU_MAX_W     560
#define SF3000_MENU_MAX_H     480
#define SF3000_BLOCK          16 /* columns turned at once: one 32-byte cache line of pixels */

#define HCFB_SET_SCALE_PARAM  0x80080d00U
#define HCFB_SET_SCALE_ENABLE 0x20000d04U
#define HCFB_WAITFORVSYNC     0x80044620U
#define HCDIS_GET_SCREEN_INFO 0xc00c0e0cU

struct hcdis_screen_info { uint32_t distype, reserved; uint16_t width, height; };
struct hcfb_scale_param  { uint16_t h_div, v_div, h_mul, v_mul; };

extern uint32_t sf3000_sound_wait_us;

/* Where the time goes, reported every ten seconds while a game runs */
struct sf3000_speed
{
   retro_time_t since;
   uint32_t frames, drawn, draw_us, show_us, sync_us, sound_us;
};

typedef struct sf3000_video
{
   struct sf3000_speed speed;
   retro_time_t last_flip;
   struct video_viewport vp;
   struct fb_fix_screeninfo fix;
   struct fb_var_screeninfo var;
   struct fb_var_screeninfo saved_var;
   retro_time_t last_frame_time;
   uint8_t *fb;
   bitmapfont_lut_t *font;
   unsigned stride;                       /* pixels per framebuffer line */
   unsigned fb_w, fb_h;                   /* framebuffer geometry        */
   unsigned lw, lh;                       /* the same, the right way up  */
   unsigned bpp;                          /* bytes per pixel: 2 or 4     */
   struct { unsigned x, y, width, height; } pic; /* the picture in it    */
   unsigned pages, page;
   unsigned map_w, map_h;                 /* source size the maps match  */
   unsigned clear_pages;                  /* pages with stale borders    */
   unsigned text_w[SF3000_MAX_PAGES];     /* width of text on each page  */
   unsigned menu_w, menu_h;
   int rotate;
   int fd;
   bool have_saved_var;
   bool rgb32;
   bool vsync;
   bool keep_aspect;
   bool should_resize;
   bool menu_active;
   bool map_is_menu;
   bool fb_cached;
   bool hw_scale;
   bool deep_ok;                          /* 32-bit colour not refused   */
   uint16_t block[SF3000_BLOCK][SF3000_H] __attribute__((aligned(32)));
   uint16_t xmap[SF3000_W];
   uint16_t ymap[SF3000_H];
   uint16_t menu[SF3000_MENU_MAX_W * SF3000_MENU_MAX_H];
} sf3000_video_t;

static void sf3000_wait_vsync(sf3000_video_t *vid)
{
   uint32_t zero = 0;
   ioctl(vid->fd, HCFB_WAITFORVSYNC, &zero);
}

static uint16_t *sf3000_page(sf3000_video_t *vid)
{
   return (uint16_t*)(vid->fb
         + (size_t)vid->page * vid->fix.line_length * vid->fb_h);
}

/* The console held the other way up: our menu says so in /tmp/turn (Video Settings > Orientation) */
bool sf3000_turned(void)
{
   FILE *in = fopen("/tmp/turn", "r");
   bool on  = in && fgetc(in) == '1';
   if (in)
      fclose(in);
   return on;
}

/* 90 as usual, 270 the other way up; SF3000_ROTATE is for tests */
static int sf3000_which_way(void)
{
   const char *rotate = getenv("SF3000_ROTATE");
   if (rotate && (atoi(rotate) == 0 || atoi(rotate) == 270))
      return atoi(rotate);
   return sf3000_turned() ? 270 : 90;
}

/* Time repeated reads: is this memory kept in the processor's cache? */
static unsigned sf3000_read_time(const volatile uint32_t *mem)
{
   unsigned i, pass;
   retro_time_t start = 0;
   for (pass = 0; pass < 9; pass++)
   {
      if (pass == 1)
         start = cpu_features_get_time_usec();
      for (i = 0; i < 4096; i++)
         (void)mem[i];
   }
   return (unsigned)(cpu_features_get_time_usec() - start);
}

/* Set the framebuffer to lw x lh, bpp bytes per pixel; the display hardware stretches it to the panel */
static bool sf3000_set_mode(sf3000_video_t *vid, unsigned lw, unsigned lh,
      unsigned bpp)
{
   int dis_fd;
   unsigned want;
   size_t page_size;
   struct hcfb_scale_param scale;
   struct hcdis_screen_info info = { 1, 0, 0, 0 };
   bool turned                   = (vid->rotate != 0);

   if (vid->fb)
   {
      /* Go through black, so nothing old shows at the wrong size */
      size_t used = MIN((size_t)vid->fix.smem_len,
            (size_t)SF3000_W * SF3000_H * 4 * SF3000_MAX_PAGES);
      memset(vid->fb, 0, used);
#if defined(__mips__)
      cacheflush((char*)vid->fb, used, DCACHE);
#endif
   }

   vid->lw   = lw;
   vid->lh   = lh;
   vid->fb_w = turned ? lh : lw;
   vid->fb_h = turned ? lw : lh;
   vid->page = 0;

   vid->var.xres           = vid->var.xres_virtual = vid->fb_w;
   vid->var.yres           = vid->fb_h;
   vid->var.xoffset        = vid->var.yoffset      = 0;
   vid->bpp                = bpp;
   vid->var.bits_per_pixel = bpp * 8;
   vid->var.red.offset     = (bpp == 4) ? 16 : 11;
   vid->var.green.offset   = (bpp == 4) ? 8  : 5;
   vid->var.blue.offset    = 0;
   vid->var.transp.offset  = (bpp == 4) ? 24 : 0;
   vid->var.red.length     = (bpp == 4) ? 8  : 5;
   vid->var.green.length   = (bpp == 4) ? 8  : 6;
   vid->var.blue.length    = (bpp == 4) ? 8  : 5;
   vid->var.transp.length  = (bpp == 4) ? 8  : 0;

   /* Ask for as many pages as the driver's memory allows */
   for (vid->pages = SF3000_MAX_PAGES; vid->pages > 0; vid->pages--)
   {
      vid->var.yres_virtual = vid->fb_h * vid->pages;
      if (ioctl(vid->fd, FBIOPUT_VSCREENINFO, &vid->var) == 0)
         break;
   }
   if (!vid->pages || ioctl(vid->fd, FBIOGET_FSCREENINFO, &vid->fix) < 0)
   {
      RARCH_ERR("[SF3000] Framebuffer rejected %ux%u, %u-bit colour.\n",
            vid->fb_w, vid->fb_h, bpp * 8);
      return false;
   }

   /* Some vendor drivers leave line_length at an earlier mode's value.
    * Allow for a little alignment, but not for a whole different width. */
   want = vid->fb_w * bpp;
   if (vid->fix.line_length < want || vid->fix.line_length > want + 64)
   {
      RARCH_LOG("[SF3000] Ignoring line length %u, using %u.\n",
            (unsigned)vid->fix.line_length, want);
      vid->fix.line_length = want;
   }
   vid->stride = vid->fix.line_length / bpp;
   page_size   = (size_t)vid->fix.line_length * vid->fb_h;
   while (vid->pages > 1 && page_size * vid->pages > vid->fix.smem_len)
      vid->pages--;
   if (page_size > vid->fix.smem_len)
   {
      RARCH_ERR("[SF3000] Framebuffer memory too small (%u bytes).\n",
            (unsigned)vid->fix.smem_len);
      return false;
   }

   scale.h_div = scale.h_mul = turned ? SF3000_H : SF3000_W;
   scale.v_div = scale.v_mul = turned ? SF3000_W : SF3000_H;
   if ((dis_fd = open("/dev/dis", O_RDWR)) >= 0)
   {
      if (     ioctl(dis_fd, HCDIS_GET_SCREEN_INFO, &info) == 0
            && info.width && info.height)
      {
         scale.h_mul = info.width;
         scale.v_mul = info.height;
      }
      close(dis_fd);
   }
   scale.h_div = vid->fb_w;
   scale.v_div = vid->fb_h;
   ioctl(vid->fd, HCFB_SET_SCALE_ENABLE, 1);
   if (     ioctl(vid->fd, HCFB_SET_SCALE_PARAM, &scale) != 0
         && (scale.h_div != scale.h_mul || scale.v_div != scale.v_mul))
      RARCH_WARN("[SF3000] The display refused to enlarge %ux%u.\n", lw, lh);
   ioctl(vid->fd, FBIOPAN_DISPLAY, &vid->var);

   RARCH_LOG("[SF3000] Framebuffer %ux%u, %u-bit, stride %u, %u page(s), screen %ux%u, turn %d.\n",
         vid->fb_w, vid->fb_h, bpp * 8, vid->stride, vid->pages,
         scale.h_mul, scale.v_mul, vid->rotate);
   return true;
}

static bool sf3000_setup_fb(sf3000_video_t *vid)
{
   if ((vid->fd = open("/dev/fb0", O_RDWR)) < 0)
   {
      RARCH_ERR("[SF3000] Cannot open /dev/fb0.\n");
      return false;
   }

   if (ioctl(vid->fd, FBIOGET_VSCREENINFO, &vid->var) < 0)
      return false;
   vid->saved_var      = vid->var;
   vid->have_saved_var = true;

   if (!sf3000_set_mode(vid, SF3000_W, SF3000_H, 2))
      return false;

   vid->fb = (uint8_t*)mmap(NULL, vid->fix.smem_len,
         PROT_READ | PROT_WRITE, MAP_SHARED, vid->fd, 0);
   if (vid->fb == MAP_FAILED)
   {
      vid->fb = NULL;
      return false;
   }
   {
      unsigned screen = sf3000_read_time((const uint32_t*)vid->fb);
      unsigned normal = sf3000_read_time((const uint32_t*)vid->menu);
      vid->fb_cached  = screen < normal * 4 + 20;
      RARCH_LOG("[SF3000] Screen memory is %s (read test %u us, normal memory %u us).\n",
            vid->fb_cached ? "cached" : "not cached", screen, normal);
   }
   /* The menu's last picture stays until there is something to show */
   if (unlink("/tmp/wave") != 0 || vid->pages != 3)
      memset(vid->fb, 0, vid->fix.smem_len);
   ioctl(vid->fd, FBIOBLANK, FB_BLANK_UNBLANK);
   return true;
}

/* The menu left its bare background in memory: it is put on the screen
 * for the time between the game and the menu (screen_stay in ui.h) */
static bool sf3000_plate(sf3000_video_t *vid)
{
   char note[64];
   size_t got = 0, size = SF3000_W * SF3000_H * 2;
   FILE *in   = NULL, *out;

   if (     vid->pages != 3 || vid->bpp != 2
         || vid->stride != SF3000_H || vid->rotate == 0
         || !(in = fopen("/tmp/plate.raw", "r")))
      return false;
   got = fread(vid->fb, 1, size, in);
   fclose(in);
   if (got != size)
      return false;
   memcpy(vid->fb + size,     vid->fb, size);
   memcpy(vid->fb + size * 2, vid->fb, size);
#if defined(__mips__)
   cacheflush((char*)vid->fb, size * 3, DCACHE);
#endif
   if ((in = fopen("/tmp/plate.at", "r")))
   {
      if (fgets(note, sizeof(note), in) && (out = fopen("/tmp/wave", "w")))
      {
         fputs(note, out);
         fclose(out);
      }
      fclose(in);
   }
   return true;
}

int sf3000_ending; /* set when RetroArch is on its way out */

/* The screen goes back as it was found: full size, 16-bit colour, with
 * the menu's background or black */
static void sf3000_let_go(sf3000_video_t *vid, bool plate)
{
   if (vid->fb && (vid->lw != SF3000_W || vid->lh != SF3000_H || vid->bpp != 2))
      sf3000_set_mode(vid, SF3000_W, SF3000_H, 2);
   if (vid->fb)
   {
      if (!plate || !sf3000_plate(vid))
         memset(vid->fb, 0, vid->fix.smem_len);
      munmap(vid->fb, vid->fix.smem_len);
      vid->fb = NULL;
   }
   if (vid->fd >= 0)
   {
      if (vid->have_saved_var)
         ioctl(vid->fd, FBIOPUT_VSCREENINFO, &vid->saved_var);
      close(vid->fd);
      vid->fd = -1;
   }
}

static sf3000_video_t *sf3000_live;

/* While a game is set aside, the console's menu has the screen (sf3000_joypad.c) */
void sf3000_video_rest(void)
{
   if (sf3000_live)
      sf3000_let_go(sf3000_live, true);
}

bool sf3000_video_wake(void)
{
   sf3000_video_t *vid = sf3000_live;
   if (!vid)
      return true;
   vid->rotate = sf3000_which_way(); /* it may have been changed meanwhile */
   if (!sf3000_setup_fb(vid))
      return false;
   vid->should_resize = true; /* size, colours and maps are worked out again */
   vid->last_flip     = 0;
   vid->speed.since   = 0;
   memset(vid->text_w, 0, sizeof(vid->text_w));
   return true;
}

static void sf3000_free(void *data)
{
   sf3000_video_t *vid = (sf3000_video_t*)data;
   if (!vid)
      return;
   prof_stop();
   if (sf3000_live == vid)
      sf3000_live = NULL;
   sf3000_let_go(vid, sf3000_ending != 0);
   if (vid->font)
      bitmapfont_free_lut(vid->font);
   free(vid);
}

static void *sf3000_init(const video_info_t *video,
      input_driver_t **input, void **input_data)
{
   settings_t *settings = config_get_ptr();
   sf3000_video_t *vid  = (sf3000_video_t*)calloc(1, sizeof(*vid));

   if (!vid)
      return NULL;

   vid->fd     = -1;
   vid->rotate = sf3000_which_way();

   if (!sf3000_setup_fb(vid))
      goto error;

   vid->rgb32         = video->rgb32;
   vid->vsync         = video->vsync;
   vid->keep_aspect   = video->force_aspect;
   vid->hw_scale      = video->smooth;
   vid->deep_ok       = (vid->rotate != 0);
   vid->should_resize = true;
   vid->menu_w        = 320;
   vid->menu_h        = 240;
   vid->vp.full_width  = vid->vp.width  = SF3000_W;
   vid->vp.full_height = vid->vp.height = SF3000_H;
   video_driver_set_size(SF3000_W, SF3000_H);

   /* So that being told to stop closes games and saves properly */
   frontend_driver_install_signal_handler();

   if (!(vid->font = bitmapfont_get_lut()) || vid->font->glyph_max < 255)
      goto error;

   if (input && input_data)
   {
      void *in    = input_driver_init_wrap(&input_sf3000,
            settings->arrays.input_joypad_driver);
      *input      = in ? &input_sf3000 : NULL;
      *input_data = in;
   }
   prof_start();
   sf3000_live = vid;
   return vid;

error:
   RARCH_ERR("[SF3000] Video init failed.\n");
   sf3000_free(vid);
   return NULL;
}

/* Work out where the picture goes and which source pixel feeds each
 * screen column and row. Only redone when something changes. */
static void sf3000_update_maps(sf3000_video_t *vid,
      unsigned width, unsigned height, bool is_menu)
{
   unsigned i;

   if (     !vid->should_resize && vid->map_is_menu == is_menu
         && vid->map_w == width && vid->map_h == height)
      return;

   vid->vp.full_width  = SF3000_W;
   vid->vp.full_height = SF3000_H;
   if (is_menu)
   {
      /* Fill the height, keep the menu's own shape */
      unsigned w     = (width * SF3000_H) / height;
      vid->vp.width  = MIN(w, SF3000_W);
      vid->vp.height = SF3000_H;
      if (vid->vp.width + 8 >= SF3000_W)
         vid->vp.width = SF3000_W;
      vid->vp.x      = (SF3000_W - vid->vp.width) / 2;
      vid->vp.y      = 0;
   }
   else
      video_driver_update_viewport(&vid->vp, false, vid->keep_aspect);

   /* Custom viewports may hang over the edge: keep them on screen */
   vid->vp.x      = MAX(0, MIN(vid->vp.x, SF3000_W - 1));
   vid->vp.y      = MAX(0, MIN(vid->vp.y, SF3000_H - 1));
   vid->vp.width  = MAX(1, MIN(vid->vp.width,  (unsigned)(SF3000_W - vid->vp.x)));
   vid->vp.height = MAX(1, MIN(vid->vp.height, (unsigned)(SF3000_H - vid->vp.y)));

   {
      unsigned lw = SF3000_W, lh = SF3000_H;
      /* 32-bit pictures keep all their colours; the menu stays at 16 */
      unsigned bpp = (vid->rgb32 && !is_menu && vid->deep_ok) ? 4 : 2;

      /* Can the display do the enlarging? Only for pictures that fill the
       * height, with sizes that divide evenly into its units. */
      if (     vid->hw_scale && !is_menu
            && vid->vp.y == 0 && vid->vp.height == SF3000_H
            && height < SF3000_H && height >= 120 && !(height & 7))
      {
         lh = height;
         lw = MIN(SF3000_W, (SF3000_W * width + vid->vp.width / 2) / vid->vp.width);
      }
      if (     (lw != vid->lw || lh != vid->lh || bpp != vid->bpp)
            && !sf3000_set_mode(vid, lw, lh, bpp))
      {
         if (bpp == 4)
            vid->deep_ok  = false;
         else
            vid->hw_scale = false;
         sf3000_set_mode(vid, SF3000_W, SF3000_H, 2);
      }
      if (vid->lh != SF3000_H)
      {
         vid->pic.width  = (vid->lw < SF3000_W) ? MIN(width, vid->lw) : vid->vp.width;
         vid->pic.x      = MIN(((unsigned)vid->vp.x * vid->lw + SF3000_W / 2) / SF3000_W,
               vid->lw - vid->pic.width);
         vid->pic.height = vid->lh;
         vid->pic.y      = 0;
      }
      else
      {
         vid->pic.x      = vid->vp.x;
         vid->pic.y      = vid->vp.y;
         vid->pic.width  = vid->vp.width;
         vid->pic.height = vid->vp.height;
      }
   }

   for (i = 0; i < vid->pic.width; i++)
      vid->xmap[i] = (i * width) / vid->pic.width;
   for (i = 0; i < vid->pic.height; i++)
      vid->ymap[i] = (i * height) / vid->pic.height;

   vid->map_w         = width;
   vid->map_h         = height;
   vid->map_is_menu   = is_menu;
   vid->should_resize = false;
   vid->clear_pages   = vid->pages;
}

#define SF3000_TO_565(v) ((uint16_t)((((v) >> 8) & 0xF800) | (((v) >> 5) & 0x07E0) | (((v) >> 3) & 0x001F)))

/* Turn one block, SF3000_BLOCK source columns wide, into lines of output.
 * Going down single columns would fetch each row from slow memory again for
 * every pixel; a block uses everything that one fetch brings in. */
static void sf3000_turn_block(sf3000_video_t *vid, const uint8_t *src,
      unsigned pitch, bool rgb32, unsigned columns)
{
   unsigned i = 0, c;
   unsigned vph = vid->pic.height;
   bool down    = (vid->rotate == 90);        /* first row goes last */

   /* Two rows and two columns at a time, using whole words */
   if (!rgb32 && !(((uintptr_t)src | pitch) & 3) && !(down && (vph & 1)))
   {
      for (; i + 1 < vph; i += 2)
      {
         const uint32_t *r0 = (const uint32_t*)(src + (size_t)vid->ymap[i] * pitch);
         const uint32_t *r1 = (const uint32_t*)(src + (size_t)vid->ymap[i + 1] * pitch);
         uint16_t *dst      = vid->block[0] + (down ? vph - 2 - i : i);

         if (i + 8 < vph)
            __builtin_prefetch(src + (size_t)vid->ymap[i + 8] * pitch);
         for (c = 0; c + 1 < columns; c += 2, dst += 2 * SF3000_H)
         {
            uint32_t p = down ? *r1++ : *r0++;
            uint32_t q = down ? *r0++ : *r1++;
            *(uint32_t*)dst              = (p & 0xFFFF) | (q << 16);
            *(uint32_t*)(dst + SF3000_H) = (p >> 16) | (q & 0xFFFF0000);
         }
         if (c < columns)
         {
            dst[0] = *(const uint16_t*)(down ? r1 : r0);
            dst[1] = *(const uint16_t*)(down ? r0 : r1);
         }
      }
   }

   for (; i < vph; i++)
   {
      const uint8_t *row = src + (size_t)vid->ymap[i] * pitch;
      uint16_t *dst      = vid->block[0] + (down ? vph - 1 - i : i);
      if (rgb32)
         for (c = 0; c < columns; c++, dst += SF3000_H)
         {
            uint32_t v = ((const uint32_t*)row)[c];
            *dst       = SF3000_TO_565(v);
         }
      else
         for (c = 0; c < columns; c++, dst += SF3000_H)
            *dst = ((const uint16_t*)row)[c];
   }
}

/* The same, 32-bit colour in and out. Half as many columns fill a cache line. */
static void sf3000_turn_block_deep(sf3000_video_t *vid, const uint8_t *src,
      unsigned pitch, unsigned columns)
{
   unsigned i, c;
   unsigned vph = vid->pic.height;
   bool down    = (vid->rotate == 90);

   for (i = 0; i < vph; i++)
   {
      const uint32_t *row = (const uint32_t*)(src + (size_t)vid->ymap[i] * pitch);
      uint32_t *dst       = (uint32_t*)vid->block[0] + (down ? vph - 1 - i : i);
      for (c = 0; c < columns; c++, dst += SF3000_H)
         *dst = row[c] | 0xFF000000;       /* solid: the layer has transparency */
   }
}

static void sf3000_blit_turned_deep(sf3000_video_t *vid, uint32_t *page,
      const uint8_t *src, unsigned pitch)
{
   unsigned x;
   unsigned vph   = vid->pic.height;
   unsigned left  = (vid->rotate == 90)
         ? (vid->lh - vid->pic.y - vph) : vid->pic.y;
   unsigned start = 0, end = 0;

   for (x = 0; x < vid->pic.width; x++)
   {
      unsigned lx   = vid->pic.x + x;
      unsigned line = (vid->rotate == 90) ? lx : (vid->lw - 1 - lx);
      unsigned sx   = vid->xmap[x];

      if (sx >= end)
      {
         start = sx - sx % (SF3000_BLOCK / 2);
         end   = MIN(start + SF3000_BLOCK / 2, vid->map_w);
         sf3000_turn_block_deep(vid, src + start * 4, pitch, end - start);
      }
      memcpy(page + (size_t)line * vid->stride + left,
            (uint32_t*)vid->block[0] + (size_t)(sx - start) * SF3000_H,
            vph * sizeof(uint32_t));
   }
}

static void sf3000_blit_turned(sf3000_video_t *vid, uint16_t *page,
      const uint8_t *src, unsigned pitch, bool rgb32)
{
   unsigned x;
   unsigned vph   = vid->pic.height;
   unsigned left  = (vid->rotate == 90)
         ? (vid->lh - vid->pic.y - vph) : vid->pic.y;
   unsigned start = 0, end = 0;               /* source columns in the block */

   for (x = 0; x < vid->pic.width; x++)
   {
      unsigned lx   = vid->pic.x + x;
      unsigned line = (vid->rotate == 90) ? lx : (vid->lw - 1 - lx);
      unsigned sx   = vid->xmap[x];

      if (sx >= end)
      {
         start = sx - sx % SF3000_BLOCK;
         end   = MIN(start + SF3000_BLOCK, vid->map_w);
         sf3000_turn_block(vid, src + start * (rgb32 ? 4 : 2), pitch, rgb32, end - start);
      }
      memcpy(page + (size_t)line * vid->stride + left,
            vid->block[sx - start], vph * sizeof(uint16_t));
   }
}

static void sf3000_blit_straight(sf3000_video_t *vid, uint16_t *page,
      const uint8_t *src, unsigned pitch, bool rgb32)
{
   unsigned x, y;
   for (y = 0; y < vid->pic.height; y++)
   {
      const uint8_t *line = src + (size_t)vid->ymap[y] * pitch;
      uint16_t *dst       = page
            + (size_t)(vid->pic.y + y) * vid->stride + vid->pic.x;
      if (rgb32)
         for (x = 0; x < vid->pic.width; x++)
         {
            uint32_t v = ((const uint32_t*)line)[vid->xmap[x]];
            dst[x]     = SF3000_TO_565(v);
         }
      else
         for (x = 0; x < vid->pic.width; x++)
            dst[x] = ((const uint16_t*)line)[vid->xmap[x]];
   }
}

static INLINE void sf3000_plot(sf3000_video_t *vid, uint16_t *page,
      unsigned x, unsigned y, uint16_t colour)
{
   size_t at;
   if (x >= vid->lw || y >= vid->lh)
      return;
   if (vid->rotate == 90)
      at = (size_t)x * vid->stride + (vid->lh - 1 - y);
   else if (vid->rotate == 270)
      at = (size_t)(vid->lw - 1 - x) * vid->stride + y;
   else
      at = (size_t)y * vid->stride + x;
   if (vid->bpp == 4)                      /* text is only black or white */
      ((uint32_t*)page)[at] = colour ? 0xFFFFFFFF : 0xFF000000;
   else
      page[at] = colour;
}

/* Text is half the size in a small mode, where the display enlarges it */
#define SF3000_FONT_SCALE (vid->lh > 300 ? 2 : 1)
#define SF3000_TEXT_Y (vid->lh - (FONT_HEIGHT + 5) * SF3000_FONT_SCALE)
#define SF3000_TEXT_H ((FONT_HEIGHT + 2) * SF3000_FONT_SCALE)

/* Wipe the text that an earlier frame left on this page */
static void sf3000_clear_text(sf3000_video_t *vid, uint16_t *page)
{
   unsigned x, y, w = vid->text_w[vid->page];
   for (x = 0; x < w; x++)
      for (y = SF3000_TEXT_Y; y < SF3000_TEXT_Y + SF3000_TEXT_H; y++)
         sf3000_plot(vid, page, x, y, 0);
   vid->text_w[vid->page] = 0;
}

static void sf3000_draw_text(sf3000_video_t *vid, uint16_t *page, const char *msg)
{
   const unsigned s = SF3000_FONT_SCALE;
   unsigned px      = 8;
   unsigned py      = SF3000_TEXT_Y + s;

   while (!string_is_empty(msg) && px + FONT_WIDTH_STRIDE * s < vid->lw)
   {
      unsigned i, j;
      uint32_t symbol = utf8_walk(&msg);
      const bool *lut;

      if (symbol > 255)
         symbol = '?';
      lut = vid->font->lut[symbol];

      for (j = 0; j < (FONT_HEIGHT + 2) * s; j++)
         for (i = 0; i < FONT_WIDTH_STRIDE * s; i++)
         {
            unsigned gx = i / s, gy = j / s;
            bool on     = gx < FONT_WIDTH && gy >= 1 && gy <= FONT_HEIGHT
                  && lut[gx + (gy - 1) * FONT_WIDTH];
            sf3000_plot(vid, page, px + i, py - s + j, on ? 0xFFFF : 0x0000);
         }
      px += FONT_WIDTH_STRIDE * s;
   }
   vid->text_w[vid->page] = px;
}

static void sf3000_flip(sf3000_video_t *vid, uint16_t *page)
{
   retro_time_t now, start = cpu_features_get_time_usec();
#if defined(__mips__)
   if (vid->fb_cached)
      cacheflush((char*)page, vid->fix.line_length * vid->fb_h, DCACHE);
#endif
   vid->var.yoffset = vid->page * vid->fb_h;
   ioctl(vid->fd, FBIOPAN_DISPLAY, &vid->var);
   now = cpu_features_get_time_usec();
   vid->speed.show_us += (uint32_t)(now - start);

   /* Waiting is only right when we are early. When late, it would cost a whole
    * extra refresh; with three pages it is safe to carry on straight away. */
   if (vid->vsync && (vid->pages < 3 || now - vid->last_flip < 15000))
   {
      sf3000_wait_vsync(vid);
      start = now;
      now   = cpu_features_get_time_usec();
      vid->speed.sync_us += (uint32_t)(now - start);
   }
   vid->last_flip = now;
   vid->page      = (vid->page + 1) % vid->pages;
}

static void sf3000_speed_report(sf3000_video_t *vid)
{
   struct sf3000_speed *s = &vid->speed;
   retro_time_t now       = cpu_features_get_time_usec();
   uint32_t took          = (uint32_t)(now - s->since);

   if (vid->menu_active || !s->since)
   {
      if (prof_on && prof_total)
         prof_reset();
      memset(s, 0, sizeof(*s));
      s->since    = now;
      s->sound_us = sf3000_sound_wait_us;
      return;
   }
   s->frames++;
   if (took >= 10000000)
   {
      float n        = s->frames * 1000.0f;
      uint32_t sound = sf3000_sound_wait_us - s->sound_us;
      RARCH_LOG("[SF3000] Speed: %.1f fps, %.1f drawn. Per frame: game %.1f ms, draw %.1f, show %.1f, waiting: screen %.1f, sound %.1f. Draw %.1f ms per picture at %ux%u.\n",
            s->frames * 1000000.0f / took, s->drawn * 1000000.0f / took,
            ((float)took - s->draw_us - s->show_us - s->sync_us - sound) / n,
            s->draw_us / n, s->show_us / n, s->sync_us / n, sound / n,
            s->drawn ? s->draw_us / (s->drawn * 1000.0f) : 0.0f, vid->lw, vid->lh);
      prof_report();
      memset(s, 0, sizeof(*s));
      s->since    = now;
      s->sound_us = sf3000_sound_wait_us;
   }
}

static bool sf3000_frame(void *data, const void *frame,
      unsigned width, unsigned height, uint64_t frame_count,
      unsigned pitch, const char *msg, video_frame_info_t *video_info)
{
   sf3000_video_t *vid = (sf3000_video_t*)data;
   const uint8_t *src  = (const uint8_t*)frame;
   bool rgb32;
   uint16_t *page;
   retro_time_t start;

   if (!vid || !vid->fb)
      return true;
   sf3000_speed_report(vid);

   /* The screen shows 60 pictures a second: when fast-forwarding,
    * do not waste time drawing ones nobody will see. */
   if (video_info->input_driver_nonblock_state)
   {
      retro_time_t now = cpu_features_get_time_usec();
      if (now - vid->last_frame_time < 16667)
         return true;
      vid->last_frame_time = now;
   }

#ifdef HAVE_MENU
   menu_driver_frame((video_info->menu_st_flags & MENU_ST_FLAG_ALIVE)
         ? true : false, video_info);
#endif

   rgb32 = vid->rgb32;
   if (vid->menu_active)
   {
      src    = (const uint8_t*)vid->menu;
      width  = vid->menu_w;
      height = vid->menu_h;
      pitch  = vid->menu_w * sizeof(uint16_t);
      rgb32  = false;
   }
   if (!src || !width || !height)
      return true;

   start = cpu_features_get_time_usec();
   sf3000_update_maps(vid, width, height, vid->menu_active);
   page = sf3000_page(vid);

   if (vid->clear_pages)
   {
      memset(page, 0, (size_t)vid->fix.line_length * vid->fb_h);
      vid->clear_pages--;
      vid->text_w[vid->page] = 0;
   }
   else if (vid->text_w[vid->page])
      sf3000_clear_text(vid, page);

   if (vid->bpp == 4)
      sf3000_blit_turned_deep(vid, (uint32_t*)page, src, pitch);
   else if (vid->rotate)
      sf3000_blit_turned(vid, page, src, pitch, rgb32);
   else
      sf3000_blit_straight(vid, page, src, pitch, rgb32);

   if (msg && *msg)
      sf3000_draw_text(vid, page, msg);
   vid->speed.draw_us += (uint32_t)(cpu_features_get_time_usec() - start);
   vid->speed.drawn++;

   sf3000_flip(vid, page);
   return true;
}

static void sf3000_set_nonblock_state(void *data, bool toggle,
      bool adaptive_vsync_enabled, unsigned swap_interval)
{
   sf3000_video_t *vid = (sf3000_video_t*)data;
   if (vid)
      vid->vsync = !toggle;
}

static bool sf3000_alive(void *data)
{
   return frontend_driver_get_signal_handler_state() != 1;
}

static bool sf3000_focus(void *data) { return true; }
static bool sf3000_suppress_screensaver(void *data, bool enable) { return false; }
static bool sf3000_has_windowed(void *data) { return false; }
static bool sf3000_set_shader(void *data,
      enum rarch_shader_type type, const char *path) { return false; }

static void sf3000_viewport_info(void *data, struct video_viewport *vp)
{
   sf3000_video_t *vid = (sf3000_video_t*)data;
   if (vid)
      *vp = vid->vp;
}

static float sf3000_get_refresh_rate(void *data) { return 60.0f; }
static uint32_t sf3000_get_flags(void *data) { return 0; }

static void sf3000_set_aspect_ratio(void *data, unsigned aspect_ratio_idx)
{
   sf3000_video_t *vid = (sf3000_video_t*)data;
   if (vid)
   {
      vid->keep_aspect   = true;
      vid->should_resize = true;
   }
}

static void sf3000_apply_state_changes(void *data)
{
   sf3000_video_t *vid = (sf3000_video_t*)data;
   if (vid)
      vid->should_resize = true;
}

static void sf3000_set_texture_frame(void *data, const void *frame, bool rgb32,
      unsigned width, unsigned height, float alpha)
{
   sf3000_video_t *vid = (sf3000_video_t*)data;
   if (     !vid || rgb32 || !width || !height
         || width > SF3000_MENU_MAX_W || height > SF3000_MENU_MAX_H)
      return;
   memcpy(vid->menu, frame, width * height * sizeof(uint16_t));
   vid->menu_w = width;
   vid->menu_h = height;
}

static void sf3000_set_texture_enable(void *data, bool state, bool full_screen)
{
   sf3000_video_t *vid = (sf3000_video_t*)data;
   if (vid)
      vid->menu_active = state;
}

static const video_poke_interface_t sf3000_poke_interface = {
   sf3000_get_flags,
   NULL, /* load_texture */
   NULL, /* unload_texture */
   NULL, /* set_video_mode */
   sf3000_get_refresh_rate,
   NULL, /* set_filtering */
   NULL, /* get_video_output_size */
   NULL, /* get_video_output_prev */
   NULL, /* get_video_output_next */
   NULL, /* get_current_framebuffer */
   NULL, /* get_proc_address */
   sf3000_set_aspect_ratio,
   sf3000_apply_state_changes,
   sf3000_set_texture_frame,
   sf3000_set_texture_enable,
   NULL, /* set_osd_msg */
   NULL, /* show_mouse */
   NULL, /* grab_mouse_toggle */
   NULL, /* get_current_shader */
   NULL, /* get_current_software_framebuffer */
   NULL, /* get_hw_render_interface */
   NULL, /* set_hdr_max_nits */
   NULL, /* set_hdr_paper_white_nits */
   NULL, /* set_hdr_contrast */
   NULL  /* set_hdr_expand_gamut */
};

static void sf3000_get_poke_interface(void *data,
      const video_poke_interface_t **iface)
{
   *iface = &sf3000_poke_interface;
}

video_driver_t video_sf3000 = {
   sf3000_init,
   sf3000_frame,
   sf3000_set_nonblock_state,
   sf3000_alive,
   sf3000_focus,
   sf3000_suppress_screensaver,
   sf3000_has_windowed,
   sf3000_set_shader,
   sf3000_free,
   "sf3000",
   NULL, /* set_viewport */
   NULL, /* set_rotation */
   sf3000_viewport_info,
   NULL, /* read_viewport */
   NULL, /* read_frame_raw */
#ifdef HAVE_OVERLAY
   NULL, /* get_overlay_interface */
#endif
   sf3000_get_poke_interface,
   NULL, /* wrap_type_to_enum */
#ifdef HAVE_GFX_WIDGETS
   NULL  /* gfx_widgets_enabled */
#endif
};
