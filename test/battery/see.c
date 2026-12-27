/* Lets the real drawing library draw the real service's overlay into memory, as on the console: 854x480 with transparency.
 * SHOTS="ms,ms,..." saves /tmp/shot_MS.raw (854x480 ARGB). Hardware parts are fake.c built with -DREAL. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <dlfcn.h>
#define CONFIG_LV_COLOR_DEPTH 32
#define LV_COLOR_DEPTH 32
#define LV_COLOR_SCREEN_TRANSP 1
#include "lvgl/lvgl.h"
_Static_assert(sizeof(lv_color_t) == 4, "colour");
#include <fcntl.h>
#include <sys/mman.h>
#include <unistd.h>
static uint32_t page[854 * 480], *turned;      /* turned: as it lies in the console's memory, for the recorder */
static lv_color_t work[854 * 480]; static int rot = 270;
static void flush(lv_disp_drv_t *d, const lv_area_t *a, lv_color_t *c) {
   if (!turned) { int f = syscall(4005 /* open */, "/tmp/fb1.raw", O_RDWR | O_CREAT, 0666); if (f < 0 || ftruncate(f, sizeof(page)) || (turned = mmap(NULL, sizeof(page), PROT_READ | PROT_WRITE, MAP_SHARED, f, 0)) == MAP_FAILED) turned = calloc(1, sizeof(page)); }
   for (int y = a->y1; y <= a->y2; y++) for (int x = a->x1; x <= a->x2; x++, c++) if (x >= 0 && y >= 0 && x < 854 && y < 480) page[y * 854 + x] = turned[rot == 90 ? 409919 - (x * 480 + 479 - y) : x * 480 + 479 - y] = c->full;
   lv_disp_flush_ready(d); }
extern void lv_draw_sw_init_ctx(), lv_draw_sw_deinit_ctx();
void lv_hc_init_ex(void *unused) {   /* offsets as in the console's own lv_hc_init_ex */
   static lv_disp_draw_buf_t b[2]; static char d[512]; (void)unused;
   lv_mem_size = 8 << 20; lv_mem_adr = calloc(1, lv_mem_size + 64);
   lv_init(); lv_disp_draw_buf_init(b, work, NULL, 854 * 480); lv_disp_drv_init((void*)d);
   *(short*)d = 854; *(short*)(d + 2) = 480; *(void**)(d + 12) = b; *(unsigned*)(d + 16) = (*(unsigned*)(d + 16) & ~0x37u) | 0x40;
   *(void**)(d + 20) = flush; *(void**)(d + 64) = lv_draw_sw_init_ctx; *(void**)(d + 68) = lv_draw_sw_deinit_ctx; *(unsigned*)(d + 72) = 84;
   if (!lv_disp_drv_register((void*)d)) { fprintf(stderr, "no display\n"); _exit(9); } }
void fbdev_set_rotate_and_resolution_sw(int r, int w, int h) { fprintf(stderr, "turned %d, %dx%d\n", r, w, h); rot = r; if (turned) memset(turned, 0x55, sizeof(page)); }      /* whatever stood there: the service has to draw all of it again */
void lv_fb_hotplug_support_set(int x) { (void)x; }
void see(long ms) {
   static char *s; static int begun; if (!begun) { begun = 1; s = getenv("SHOTS"); }
   while (s && *s && ms >= atol(s)) { char n[64]; sprintf(n, "/tmp/shot_%05ld.raw", atol(s)); FILE *f = fopen(n, "wb"); fwrite(page, 1, sizeof(page), f); fclose(f); s = strchr(s, ','); if (s) s++; } }
