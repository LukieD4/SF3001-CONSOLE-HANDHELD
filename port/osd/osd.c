/* osd.so : messages on top of games and menus, low power mode, and the backlight. Our own code.
 *
 * Loaded into the stock 'cubevol' service (firmware v1.50) through /etc/inittab, because that service owns the layer above the picture.
 * It takes over one library call, lv_timer_handler, which cubevol makes about 50 times a second, does its own small jobs, and passes the call on.
 * Without this file cubevol works as before.
 *
 * Other programs write lines to /tmp/osd:       toast ICON|TEXT|SMALL TEXT   hush TEXT   turn 0|1   light PERCENT   cap PERCENT   low auto|on|off   tune PERCENT   dim 0|1   sleep 0|1   menu 0|1   guess 0|1
 * and read /tmp/osd.state:                      bat PERCENT mv N charge 0|1 low 0|1 light PERCENT card 0|1 base PERCENT menu 0|1 shots N cap PERCENT tune PERCENT      (tune: the music's own volume; shots: screenshots taken since power-on; base: the setting, before low power lowers it; cap: the most light in low power mode)
 * Both brightnesses are kept in retroarch/menu/light.txt, whoever changes them.
 */
#define _GNU_SOURCE
#include <ctype.h>
#include <dirent.h>
#include <dlfcn.h>
#include <errno.h>
#include <fcntl.h>
#include <stdarg.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <linux/fb.h>
#include <signal.h>
#include <sys/ioctl.h>
#include <sys/ipc.h>
#include <sys/mman.h>
#include <sys/reboot.h>
#include <sys/shm.h>
#include <sys/stat.h>
#include <sys/sysmacros.h>
#include <sys/wait.h>
#include <time.h>
#include <unistd.h>
#include "icons.h"
#include "see.h"
#include "../files/audio/drivers/sf3000_music.h"
#include "../front/simple.h"

/* ---- the drawing library (LVGL 8.3), only what is needed */
typedef void obj; typedef struct { int16_t x, y; } point; typedef struct { uint32_t full; } colour;
extern obj *lv_obj_create(obj *), *lv_label_create(obj *), *lv_disp_get_layer_top(void *);
extern int  lv_obj_is_valid(obj *);
typedef struct { int16_t x1, y1, x2, y2; } area; extern obj *lv_disp_get_scr_act(void *), *lv_disp_get_layer_sys(void *), *lv_obj_get_child(obj *, int32_t); extern uint32_t lv_obj_get_child_cnt(obj *); extern void lv_obj_invalidate(obj *); extern void lv_obj_get_coords(obj *, area *); extern _Bool lv_obj_has_flag(obj *, uint32_t);
extern void lv_obj_del(obj *), lv_obj_set_size(obj *, int, int), lv_obj_set_pos(obj *, int, int), lv_obj_clear_flag(obj *, uint32_t), lv_obj_add_flag(obj *, uint32_t), lv_label_set_text(obj *, const char *);
extern void lv_obj_set_y(obj *, int), lv_obj_set_style_bg_opa(obj *, int, uint32_t), lv_obj_set_style_radius(obj *, int, uint32_t), lv_obj_set_style_border_width(obj *, int, uint32_t), lv_obj_set_style_bg_img_src(obj *, const void *, uint32_t);
extern void lv_obj_set_style_pad_top(obj *, int, uint32_t), lv_obj_set_style_pad_bottom(obj *, int, uint32_t), lv_obj_set_style_pad_left(obj *, int, uint32_t), lv_obj_set_style_pad_right(obj *, int, uint32_t), lv_obj_set_style_text_font(obj *, const void *, uint32_t);
extern void lv_obj_set_style_bg_color(obj *, colour, uint32_t), lv_obj_set_style_text_color(obj *, colour, uint32_t), lv_txt_get_size(point *, const char *, const void *, int, int, int, int);
extern const char lv_font_montserrat_16[], lv_font_montserrat_18[], lv_font_montserrat_22[], lv_font_montserrat_28[];
#define W 854
#define H 480

static uint32_t now;                /* ms since power-on */
static void note(const char *f, ...)      /* start.sh copies this file to the card with the log */
{
   char b[300]; va_list a; FILE *h; struct timespec c; va_start(a, f); vsnprintf(b, sizeof(b), f, a); va_end(a); clock_gettime(CLOCK_MONOTONIC, &c);
   fprintf(stderr, "[osd] %s\n", b); if ((h = fopen("/tmp/osd.log", "a"))) { fprintf(h, "%u s  %s\n", (unsigned)c.tv_sec, b); fclose(h); }
}

/* ---- inside cubevol v1.50 */
#define LAYER_SWITCH ((int (*)(int))0x405458)            /* shows or hides the layer */
#define LAYER_KNOWN  (*(volatile int *)0x44a1c8)         /* what cubevol thinks the layer is */
#define BATTERY_ICON (*(obj **)0x44aad0)
#define LIGHT_BAR    (*(obj **)0x44ab40)
#define BATTERY_FD   (*(int *)0x44a1d0)
#define CHARGER_FD   (*(int *)0x44a1d4)
#define NO_PHONES    (*(volatile signed char *)0x44aaa4)
static int known_program(void)      /* the few instructions around everything used above */
{
   static const struct { uint32_t at, word; } w[] = { { 0x405458, 0x27bdffd8 }, { 0x405478, 0x0c10e518 }, { 0x405494, 0x24054611 }, { 0x406adc, 0x8c44aad0 }, { 0x406af0, 0x8e03a1c8 }, { 0x4076a8, 0x8e24ab40 }, { 0x406558, 0x8c44a1d4 }, { 0x406580, 0x8c44a1d0 }, { 0x406bb0, 0x8224aaa4 }, { 0x406888, 0x2610abd0 }, { 0x4068a0, 0x8e040018 }, { 0x4068a4, 0x8e04001c }, { 0x4084ac, 0x00041942 }, { 0x406830, 0x27bdffe0 }, { 0x405200, 0x8e240008 }, { 0x405210, 0x8e24000c }, { 0x40692c, 0x8e040010 }, { 0x406938, 0x8e040014 } };
   unsigned i; char me[64] = ""; int n = readlink("/proc/self/exe", me, sizeof(me) - 1); (void)n;
   if (!getenv("OSD_ANY") && !strstr(me, "cubevol")) return 0;
   for (i = 0; i < sizeof(w) / sizeof(*w); i++) if ((*(uint32_t *)w[i].at & (i == 8 ? 0xffc0ffff : ~0u)) != (w[i].word & (i == 8 ? 0xffc0ffff : ~0u))) { note("not the cubevol this was made for (%x)", w[i].at); return 0; }
   return 1;
}

static uint32_t clock_ms(void) { struct timespec t; clock_gettime(CLOCK_MONOTONIC, &t); return t.tv_sec * 1000u + t.tv_nsec / 1000000; }
static uint32_t *joy;               /* the buttons, as cubevol publishes them */
static int in_menu, guess = 1;      /* our menu is on screen; the time of day is only an estimate */

/* ---- the console held the other way up: everything on this layer turns with it. cubevol sets the layer up itself, through this call */
static int turned; static uint32_t turn_at;
void fbdev_set_rotate_and_resolution_sw(int r, int w, int h)
{
   static void (*real)(int, int, int); if (!real) real = (void (*)(int, int, int))dlsym(RTLD_NEXT, "fbdev_set_rotate_and_resolution_sw");
   if (real) real(r == 270 && turned ? 90 : r, w, h);
}
static void turn_to(int on)
{
   if (on == turned) return; turned = on; fbdev_set_rotate_and_resolution_sw(270, H, W); note("the picture is %s", on ? "turned" : "as usual");
   lv_obj_invalidate(lv_disp_get_scr_act(NULL)); lv_obj_invalidate(lv_disp_get_layer_top(NULL)); lv_obj_invalidate(lv_disp_get_layer_sys(NULL)); turn_at = now | 1;      /* this clears the layer and switches it off until something is drawn */
}

/* ---- messages */
typedef struct { const pic_t *pic; char text[96], small[96]; } note_t;
static note_t queue[6]; static int queued;
static struct { obj *box, *pic, *a, *b; int h, y; uint32_t since; int leaving; } t;
static obj *card_box; static int layer_on;
static obj *plain(obj *parent, int x, int y, int w, int h, int radius, int dark)
{
   obj *o = lv_obj_create(parent); colour c = { 0xff0c0d12 };
   lv_obj_set_pos(o, x, y); lv_obj_set_size(o, w, h); lv_obj_clear_flag(o, 16); lv_obj_set_style_border_width(o, 0, 0); lv_obj_set_style_radius(o, radius, 0);
   lv_obj_set_style_pad_top(o, 0, 0); lv_obj_set_style_pad_bottom(o, 0, 0); lv_obj_set_style_pad_left(o, 0, 0); lv_obj_set_style_pad_right(o, 0, 0);
   lv_obj_set_style_bg_color(o, c, 0); lv_obj_set_style_bg_opa(o, dark, 0); return o;
}
static obj *picture(obj *parent, const pic_t *p, int x, int y) { obj *o = plain(parent, x, y, p->head >> 10 & 2047, p->head >> 21, 0, 0); lv_obj_set_style_bg_img_src(o, p, 0); return o; }
static obj *words(obj *parent, const char *s, const void *font, uint32_t ink, int x, int y) { obj *o = lv_label_create(parent); colour c = { ink }; lv_label_set_text(o, s); lv_obj_set_style_text_font(o, font, 0); lv_obj_set_style_text_color(o, c, 0); lv_obj_set_pos(o, x, y); return o; }
static int wide(const char *s, const void *font) { point p = { 0, 0 }; lv_txt_get_size(&p, s, font, 0, 0, 4000, 0); return p.x; }
/* Messages about the same thing: only the newest is true. Songs that were passed over, or a pause that is over, must not be read out one by one afterwards. 0: each one counts (achievements, warnings) */
static int about(const note_t *n)
{
   if (n->pic == &pic_note) return 1; if (n->pic == &pic_phones) return 2; if (n->pic == &pic_camera) return 3; if (!strncmp(n->text, "Low power mode", 14)) return 4;
   return strstr(n->text, "avourites") ? 5 : 0;
}
static int renew;      /* the message on screen has new words: change it where it stands */
static void toast(const char *icon, const char *text, const char *small)
{
   note_t n; unsigned i; int k; memset(&n, 0, sizeof(n)); n.pic = &pic_info;
   for (i = 0; i < sizeof(pics) / sizeof(*pics); i++) if (!strcmp(pics[i].name, icon)) n.pic = pics[i].pic;
   snprintf(n.text, sizeof(n.text), "%s", simple(text)); snprintf(n.small, sizeof(n.small), "%s", simple(small ? small : ""));
   for (k = 0; k < queued; k++) if (about(&n) ? about(&queue[k]) == about(&n) : queue[k].pic == n.pic && !strcmp(queue[k].text, n.text)) { if (!k && t.box && (about(&n) || strcmp(queue[0].small, n.small))) renew = 1; queue[k] = n; note("message, in place: %s | %s", n.text, n.small); return; }
   if (queued == 6) { memmove(queue + 1, queue + 2, 4 * sizeof(n)); queued--; }
   queue[queued++] = n; note("message: %s | %s", n.text, n.small);
}
#define SLIDE_MS 220
#define STAY_MS  3600
#define STAY (queued > 2 ? STAY_MS / 2 : STAY_MS)
static void hush(const char *text)      /* this message is out of date: one on screen leaves at once, one that waits never comes */
{
   int i = 0; if (t.box && queued) { if (!strcmp(queue[0].text, text) && now - t.since < SLIDE_MS + (uint32_t)STAY) t.since = now - SLIDE_MS - STAY; i = 1; }
   for (; i < queued; i++) if (!strcmp(queue[i].text, text)) { queued--; memmove(queue + i, queue + i + 1, (queued - i) * sizeof(note_t)); i--; }
}
static int asleep;
static void message_make(void)
{
   note_t *n = &queue[0]; const void *big = lv_font_montserrat_22, *little = lv_font_montserrat_16; int w = wide(n->text, big), w2 = *n->small ? wide(n->small, little) : 0;
   if (w > W - 140) { big = lv_font_montserrat_18; w = wide(n->text, big); }
   if (w2 > w) w = w2;
   if (w > W - 100) w = W - 100;
   t.h = *n->small ? 62 : 46; w += 74; t.box = plain(lv_disp_get_layer_top(NULL), (W - w) / 2, -t.h, w, t.h, 23, 205);
   t.pic = picture(t.box, n->pic, 15, (t.h - 28) / 2); t.a = words(t.box, n->text, big, 0xffffffff, 54, *n->small ? 8 : 10); if (*n->small) t.b = words(t.box, n->small, little, 0xffc8ccd6, 54, 34);
   t.since = now; t.leaving = 0; t.y = -t.h;
}
static void messages(void)
{
   if (!t.box) renew = 0;
   if (asleep) { queued = 0; if (t.box) { lv_obj_del(t.box); t.box = NULL; } return; }      /* nobody is looking, and showing it could light the screen */
   if (!t.box && queued && !card_box) message_make();
   if (t.box)
   {
      uint32_t age, stay = STAY; int y = 16; float k;
      if (renew) { renew = 0; lv_obj_del(t.box); t.box = NULL; message_make(); lv_obj_set_y(t.box, t.y = 16); t.since = now - SLIDE_MS; }
      age = now - t.since;
      if (age < SLIDE_MS) { k = 1 - (float)age / SLIDE_MS; y = 16 - (int)((t.h + 16) * k * k); }
      else if (age > SLIDE_MS + stay) { k = (float)(age - SLIDE_MS - stay) / SLIDE_MS; y = 16 - (int)((t.h + 16) * k * k); if (k >= 1) { lv_obj_del(t.box); t.box = NULL; memmove(queue, queue + 1, --queued * sizeof(note_t)); return; } }
      if (y != t.y) lv_obj_set_y(t.box, t.y = y);
   }
}

/* ---- the card */
static struct { int gone, back, dark, held; uint32_t miss, since, seen_at, stay; } card;      /* dark: the screen is off while the card is out */
static void card_panel(const pic_t *p, const char *a, const char *b)
{
   int w = wide(a, lv_font_montserrat_28), w2 = wide(b, lv_font_montserrat_18); obj *l;
   if (card_box) lv_obj_del(card_box);
   if (t.box) { lv_obj_del(t.box); t.box = NULL; }
   card_box = plain(lv_disp_get_layer_top(NULL), (W - 520) / 2, (H - 224) / 2, 520, 224, 30, 248); picture(card_box, p, 218, 24);
   l = words(card_box, a, lv_font_montserrat_28, 0xffffffff, (520 - w) / 2, 122); l = words(card_box, b, lv_font_montserrat_18, 0xffc8ccd6, (520 - w2) / 2, 168); (void)l;
}
static int card_there(void) { return !access("/sys/block/mmcblk0", F_OK) || !access("/sys/block/mmcblk1", F_OK); }
/* Pulled out and put back faster than the check above looks, the card is there again, but as another one: everything that runs is still tied to the first, and nothing can be read any more. So look for that first one, by its number */
static int card_ours(void)
{
   static char at[48]; struct stat s; char p[48], to[200]; int n; if (*at) return readlink(at, to, sizeof(to)) > 0;
   if (!stat("/mnt/sdcard", &s)) { snprintf(p, sizeof(p), "/sys/dev/block/%u:%u", major(s.st_dev), minor(s.st_dev)); if ((n = readlink(p, to, sizeof(to) - 1)) > 0) { to[n] = 0; if (strstr(to, "mmcblk")) { strcpy(at, p); note("card is %s", strrchr(p, '/') + 1); } } }
   return card_there();
}
/* The card's driver writes its list of used space only when a file is closed or fsynced. After a delete or a swap neither happens, sync() does not reach it, and a power cut then leaves the old file's space marked as used for ever (tried on the real driver, test/exfat). So: fsync any file of the card */
static void card_settle(void) { int f = open("/mnt/sdcard/retroarch/retroarch.cfg", O_RDONLY); if (f >= 0) { fsync(f); close(f); } sync(); }
static int light_now;
#define CARD_ASK_MS  30000      /* the message stays this long, and this long after a button */
#define CARD_WAKE_MS 15000
static void card_ask(uint32_t stay)
{
   int d; card.dark = 0; card.seen_at = now; card.stay = stay; card_panel(&pic_nocard, "Please insert the SD card", "The console runs from it");
   if ((d = open("/dev/fb0", O_RDWR | O_CLOEXEC)) >= 0) { ioctl(d, FBIOBLANK, FB_BLANK_UNBLANK); close(d); }      /* the program that switched it off may not answer any more */
}
static void card_dark(void)      /* nothing goes on without the card: screen off, and the programs that would keep the processor busy (or the sound going) are stopped. The restart afterwards ends them */
{
   DIR *d; struct dirent *e; char p[64], name[32]; FILE *h; int n = 0; card.dark = 1; card.held = 1; if (card_box) { lv_obj_del(card_box); card_box = NULL; }
   if ((d = opendir("/proc"))) { while ((e = readdir(d))) { int pid = atoi(e->d_name); if (pid < 2) continue; snprintf(p, sizeof(p), "/proc/%d/comm", pid); if (!(h = fopen(p, "r"))) continue; *name = 0; if (fgets(name, sizeof(name), h)) name[strcspn(name, "\n")] = 0; fclose(h); if ((!strcmp(name, "retroarch") || !strcmp(name, "media") || !strcmp(name, "record")) && !kill(pid, SIGSTOP)) n++; } closedir(d); }
   note("no card: screen off, %d programs stopped", n);
}
static void card_watch(void)
{
   static uint32_t next;
   if (card.gone && !card.back)
   {
      int b = joy && *joy & 0xffff;
      if (b && !card.held) { if (card.dark) { note("no card: a button"); card_ask(CARD_WAKE_MS); } else card.seen_at = now; }
      card.held = b; if (!card.dark && now - card.seen_at > card.stay) card_dark();
   }
   if ((int32_t)(now - next) < 0) return;
   next = now + 400;
   if (!card.gone)
   {
      static int seen; if (card_ours()) { seen = 1; card.miss = 0; return; }
      if (!seen) return;                                             /* only a card that was there can be removed */
      if (!card.miss) { card.miss = now; return; }                   /* twice in a row, so that a hiccup says nothing */
      card.gone = 1; card.since = now; note("card removed%s", asleep ? " while asleep" : ""); if (asleep) card_dark(); else card_ask(CARD_ASK_MS);
   }
   else if (!card.back) { if (card_there()) { card.back = 1; card.since = now; if (card.dark) card_ask(0); card_panel(&pic_newcard, "SD card found", "Starting again..."); note("card is back"); } }
   else if (!card_there()) { card.back = 0; card_ask(CARD_ASK_MS); }
   else if (now - card.since > 2500) { note("restart"); reboot(RB_AUTOBOOT); card.since = now; }      /* the programs still tied to the removed card cannot go on */
}

/* ---- battery */
static struct { int fd_ok, charging, percent, level10; float mv, calm; uint32_t plug_at, unplug_at, low_at; float minute[12]; int minutes, raw, weak, trend_n; float trend[5]; uint32_t trend_at, seen_at; } bat = { .percent = -1 };
#define FILLING (bat.charging && !bat.weak)      /* something is plugged in, and the battery does not go on falling */
static int raw_mv(int fd) { unsigned char r = 0; return fd >= 0 && read(fd, &r, 1) == 1 ? r * 1890 / 241 : -1; }
static float raw_fine(int fd) { unsigned char r = 0; return fd >= 0 && read(fd, &r, 1) == 1 ? r * 1890 / 241.f : -1; }
static int low_mode /* 0 automatic, 1 on, 2 off */, low_on, low_why, light_want = -1, light_cap = 28;      /* per cent: the setting, and the most in low power mode */
static void low_power(int on, const char *text, const char *small)
{
   if (on == low_on) return;
   low_on = on; if (text) toast(on ? "leaf" : "bolt", text, small);
}
static int busy;      /* a game or a film is running: the reading is about 8 mV lower for as long as that lasts (console's log, 2026-12-26: 1121 to 1112, 1167 to 1161) */
static void busy_ask(void) { char l[200] = ""; FILE *h = fopen("/tmp/front_run", "r"); if (!h) return; if (fgets(l, sizeof(l), h)) busy = strstr(l, "cores/") || !strncmp(l, "movie", 5); fclose(h); }
static int percent_of(float mv)      /* between the console's own steps; below 1070 mV its icon turns red, and this must say 10% or less too */
{
   static const float at[] = { 1000, 1070, 1140, 1210, 1280 }; static const int pc[] = { 1, 11, 50, 75, 100 }; int i, p = mv <= at[0] ? 1 : 100;
   for (i = 0; i < 4; i++) if (mv >= at[i] && mv < at[i + 1]) p = pc[i] + (int)((mv - at[i]) / (at[i + 1] - at[i]) * (pc[i + 1] - pc[i]));
   return p;
}
/* One step of the sensor is 4%, and the reading rises again whenever the console has less to do. So the number shown follows a slow average, one per cent at a time, and only downwards
 * unless the charger is in. Starting a film or a game pulls the voltage down for a while, which must not count as used up: hence the slow average, and no more than 1% in 20 seconds.
 * (With the charger in and a game running it can still fall, so there both ways are allowed, after a clear change of direction.) */
static void battery_show(void)
{
   static int way = -1, plugged; static uint32_t step_at, red_at; int p = percent_of(bat.calm), d;
   if (bat.percent < 0 || now < 20000) { bat.percent = percent_of(bat.calm = bat.mv); plugged = FILLING; way = plugged ? 1 : -1; return; }      /* just started: settling */
   if (FILLING != plugged) { plugged = FILLING; way = plugged ? 1 : -1; }
   if (bat.mv >= 1070 || FILLING) red_at = 0; else if (!red_at) red_at = now | 1; else if (now - red_at > 10000 && bat.percent > 10) { bat.percent = 10; return; }
   d = p - bat.percent; if (d * way < 0 && abs(d) >= (plugged ? 4 : 15) && (plugged || percent_of(bat.mv) - bat.percent >= 15)) way = -way;      /* 15: a charger that was not noticed; the quick reading must agree, as the slow one lags behind a sudden drop */
   if (!d || d * way < 0 || now - step_at < (plugged ? 3000 : 20000)) { if (!d && !plugged) way = -1; return; }
   step_at = now; bat.percent += way;
}
#define UNPLUG_MS 12000
/* The charger's sign only says that something is plugged in, and it can stay on without a charger. What counts is the battery: if it goes on falling for four minutes, it is not being charged */
static void charge_watch(void)
{
   static int had = -1; int k, on; bat.raw = raw_mv(CHARGER_FD); on = bat.raw >= 400;
   if (on != had) { static int told; if (told++ < 200) note("charger signal %d mV", bat.raw); had = on; }
   if (on) { bat.seen_at = now | 1; if (!bat.charging) { bat.charging = 1; bat.weak = bat.trend_n = 0; bat.plug_at = bat.trend_at = now; } }
   else if (bat.charging && now - bat.seen_at > UNPLUG_MS) { bat.charging = bat.weak = 0; bat.unplug_at = now; bat.minutes = 0; }      /* the signal drops out now and then while plugged in */
   if (!bat.charging || bat.mv <= 0 || (int32_t)(now - bat.trend_at) < 20000) return;
   bat.trend_at = now + 40000;      /* once a minute, the first after 20 s, when plugging in has lifted the reading */
   if (bat.trend_n == 5) { memmove(bat.trend, bat.trend + 1, 4 * sizeof(float)); bat.trend_n = 4; }
   bat.trend[bat.trend_n++] = bat.mv + 8 * busy; if (bat.trend_n < 5) return;
   k = bat.trend[4] - bat.trend[0] <= -5 ? 1 : bat.trend[4] - bat.trend[0] >= 3 ? 0 : bat.weak;
   if (k != bat.weak) { bat.weak = k; bat.minutes = 0; note("plugged in, battery %s: %.1f to %.1f mV in 4 minutes", k ? "still falling" : "filling", bat.trend[0], bat.trend[4]); if (k) toast("bolt", "Not really charging", "The battery is still falling"); }
}
static void battery_watch(void)
{
   static uint32_t next, next_minute; static int start_done; float v; int was = FILLING;
   if ((int32_t)(now - next) < 0) return;
   next = now + 500;
   charge_watch();
   if ((v = raw_fine(BATTERY_FD)) > 0) { if (bat.mv <= 0) bat.mv = bat.calm = v; else { bat.mv += (v - bat.mv) * .06f; bat.calm += (v + 8 * busy - bat.calm) * .004f; } }      /* settle in about 10 seconds and 2 minutes */
   if (bat.mv > 0) battery_show();
   { static int warned; if (FILLING || bat.percent > 12) warned = 0; else if (!warned && now > 25000 && bat.percent >= 0 && bat.percent <= 5) { warned = 1; toast("bolt", "Battery almost empty", "Save your game, then charge"); } }
   if (!start_done && now > 15000) { start_done = 1; next_minute = now; }
   /* every minute: is it dropping fast? Both halves of the last ten minutes must drop, so that a heavier game, which lowers the reading once, does not count */
   if (start_done && bat.mv > 0 && (int32_t)(now - next_minute) >= 0)
   {
      FILE *h; next_minute = now + 60000;
      if (bat.minutes == 11) { memmove(bat.minute, bat.minute + 1, 10 * sizeof(float)); bat.minutes = 10; }
      bat.minute[bat.minutes++] = bat.mv;
      if ((h = fopen("/tmp/osd.log", "a"))) { fprintf(h, "%u min  %.1f mV  %d%%  charging %d  low power %d  light %d  menu %d  charger %d mV\n", now / 60000, bat.mv, bat.percent, FILLING, low_on, light_now, in_menu, bat.raw); fclose(h); }
   }
   if (FILLING)
   {
      bat.low_at = 0; bat.minutes = 0;
      if (low_on && low_mode == 0 && bat.percent > 20 && now - bat.plug_at > 3000) low_power(0, "Charging", "Low power mode is off");
   }
   else if (low_mode == 0 && !low_on && !was && start_done)
   {
      if (bat.percent >= 0 && bat.percent <= 10) { if (!bat.low_at) bat.low_at = now | 1; else if (now - bat.low_at > 20000) { low_why = 1; low_power(1, "Battery is at 10%", "Low power mode is on"); } } else bat.low_at = 0;
      if (bat.minutes == 11 && now - bat.unplug_at > 900000u && bat.minute[0] - bat.minute[5] >= 13 && bat.minute[5] - bat.minute[10] >= 13) { low_why = 2; bat.minutes = 0; low_power(1, "The battery is draining fast", "Low power mode is on"); }
   }
}

/* ---- backlight: per cent to the device's 0..255 the way cubevol does it, so that its own bar agrees */
static int dim;
static int to_light(int p) { return p > 100 ? 255 : p >= 43 ? p * p / 43 + 23 : (p < 0 ? 0 : p) + 23; }
static int to_percent(int v) { int p; for (p = 0; p < 100 && to_light(p) < v; p++); return p; }
static int light_read(void) { int v = -1, d = open("/dev/backlight", O_RDWR); if (d < 0) return -1; if (read(d, &v, 4) != 4) v = -1; close(d); return v; }
static void light_write(int v) { int d = open("/dev/backlight", O_RDWR); if (d < 0) return; if (write(d, &v, 4) == 4) light_now = v; fsync(d); close(d); }
#define LIGHT_FILE "/mnt/sdcard/retroarch/menu/light.txt"
static struct { int want, cap, asked; uint32_t at, try_at; } kept = { -1, -1 };      /* what is on the card. asked: somebody has set a brightness since power-on */
static void light_keep(void)
{
   FILE *h; int a, b; if (card.gone) return;
   if (!kept.asked && now < 20000 && kept.want < 0)      /* the last session's, before the menu is even there */
   {
      if ((int32_t)(now - kept.try_at) < 0) return;
      kept.try_at = now + 500; if (!(h = fopen(LIGHT_FILE, "r"))) return;
      if (fscanf(h, "%d %d", &a, &b) == 2 && a >= 0 && a <= 100 && b >= 0 && b <= 100) { light_want = kept.want = a; light_cap = kept.cap = b; }
      fclose(h); return;
   }
   if (!kept.asked || (light_want == kept.want && light_cap == kept.cap) || lv_obj_is_valid(LIGHT_BAR)) { kept.at = now; return; }
   if (now - kept.at < 1500) return;      /* once, when it stays */
   kept.at = now; if (!(h = fopen(LIGHT_FILE ".new", "w"))) return;
   a = fprintf(h, "%d %d\n", light_want, light_cap) > 0 && !fflush(h) && !fsync(fileno(h)); if (!fclose(h) && a && !rename(LIGHT_FILE ".new", LIGHT_FILE)) { card_settle(); kept.want = light_want; kept.cap = light_cap; note("brightness kept: %d%%, in low power mode %d%%", light_want, light_cap); }
}
static void light_set(int *which, int p) { *which = p < 0 ? 0 : p > 100 ? 100 : p; if (which == &light_cap && light_cap > light_want) light_want = light_cap; kept.asked = 1; }
static void light_watch(void)
{
   static int bar; static uint32_t next, off_at; int to, p, up, dark = card.gone ? card.dark : asleep;
   if (light_want < 0) { light_now = light_read(); if (light_now < 0) return; light_want = light_now < 23 ? 60 : to_percent(light_now); }
   up = lv_obj_is_valid(LIGHT_BAR);
   if (up && !dark) { bar = 1; dim = 0; return; }                              /* the user is changing it with the volume buttons: hands off */
   if (bar) { bar = 0; if ((to = light_read()) >= 0) { light_now = to; light_set(low_on ? &light_cap : &light_want, to_percent(to)); } }
   if ((int32_t)(now - next) < 0) return;
   next = now + 20; p = light_want; if (low_on && p > light_cap) p = light_cap;
   if (dim && p > 4) p = 4;
   to = dark ? 0 : to_light(p); if (dark && now - off_at > 2000) { off_at = now; light_now = -1; }      /* off again, should anything have switched it on */
   if (to == light_now) return;
   if (!dark && light_now > 0) { int step = abs(to - light_now) / 8 + 2; if (to > light_now + step) to = light_now + step; else if (to < light_now - step) to = light_now - step; }      /* a soft change */
   light_write(to);
}

/* ---- R2 + Start: a picture of the screen, as a PNG in retroarch/screenshots. The screen is copied at once; a second process packs and saves it, so the buttons go on */
#define SHOTS "/mnt/sdcard/retroarch/screenshots/"
static struct { int pid, down; uint32_t since; int (*pack)(unsigned char *, unsigned long *, const unsigned char *, unsigned long, int); unsigned long (*crc)(unsigned long, const unsigned char *, unsigned); } cam;
static unsigned char *put32(unsigned char *p, uint32_t v) { p[0] = v >> 24; p[1] = v >> 16; p[2] = v >> 8; p[3] = v; return p + 4; }
static int png_part(int f, const char *type, const unsigned char *d, uint32_t n) { unsigned char h[8], t[4]; unsigned long c; put32(h, n); memcpy(h + 4, type, 4); c = cam.crc(0, h + 4, 4); if (n) c = cam.crc(c, d, n); put32(t, (uint32_t)c); return write(f, h, 8) == 8 && (!n || write(f, d, n) == (ssize_t)n) && write(f, t, 4) == 4; }
static int film_on(void) { char l[40] = ""; FILE *h; if (!in_menu || !(h = fopen("/tmp/front_run", "r"))) return 0; if (fgets(l, sizeof(l), h)) {} fclose(h); return !strncmp(l, "movie", 5); }      /* films are not in the screen's memory */
static void shot_name(char *b, size_t n, const char *dir, const char *end)      /* the game, then the time; numbered while the time is not known */
{
   char who[200] = "SF3001", l[900], *p; time_t s = time(NULL); struct tm m; int i; FILE *h;
   if (!in_menu) { snprintf(who, sizeof(who), "RetroArch"); if ((h = fopen("/tmp/front_run", "r"))) { if (fgets(l, sizeof(l), h) && fgets(l, sizeof(l), h) && (p = strrchr(l, '/'))) { char *q; p++; p[strcspn(p, "\r\n")] = 0; if ((q = strrchr(p, '.'))) *q = 0; if ((q = strpbrk(p, "([")) && q > p) { while (q > p && q[-1] == ' ') q--; *q = 0; } if (*p) snprintf(who, sizeof(who), "%.150s", p); } fclose(h); } }
   if (s > 1735689600) { gmtime_r(&s, &m); snprintf(l, sizeof(l), "%s %04d-%02d-%02d %02d.%02d.%02d", who, m.tm_year + 1900, m.tm_mon + 1, m.tm_mday, m.tm_hour, m.tm_min, m.tm_sec); snprintf(b, n, "%s%s.%s", dir, l, end); if (access(b, F_OK)) return; } else snprintf(l, sizeof(l), "%s", who);
   for (i = 1; i < 10000; i++) { snprintf(b, n, "%s%.200s %04d.%s", dir, l, i, end); if (access(b, F_OK)) return; }
}
static int shot_save(const unsigned char *px, const struct fb_var_screeninfo *v)      /* the panel is on its side: picture (x, y) is at page (479 - y, x). Smaller pages are enlarged, as the screen does */
{
   int w = v->xres, h = v->yres, deep = v->bits_per_pixel / 8, x, y, f, ok; size_t raw = (size_t)H * (W * 3 + 1); unsigned long size = raw + raw / 500 + 100; unsigned char *b = malloc(raw), *z = malloc(size), head[13], *o = b; char name[500], part[520]; if (!b || !z) return 1;
   for (y = 0; y < H; y++)
   {
      int pa = ((2 * (H - 1 - y) + 1) * w * 128 / H - 128), pf, p0; if (pa < 0) pa = 0; p0 = pa >> 8; pf = w == H ? 0 : pa & 255; *o++ = 0;
      for (x = 0; x < W; x++, o += 3)
      {
         int qa = ((2 * x + 1) * h * 128 / W - 128), q0, qf, i, j, c[3] = { 0, 0, 0 }; if (qa < 0) qa = 0; q0 = qa >> 8; qf = h == W ? 0 : qa & 255;
         for (j = 0; j <= (qf > 0); j++) for (i = 0; i <= (pf > 0); i++)
         {
            int yy = q0 + j < h ? q0 + j : h - 1, xx = p0 + i < w ? p0 + i : w - 1, k = (j ? qf : 256 - qf) * (i ? pf : 256 - pf); const unsigned char *s = px + ((size_t)yy * w + xx) * deep;
            if (deep == 2) { unsigned a = s[0] | s[1] << 8; c[0] += (int)((a >> 11) * 255 / 31) * k; c[1] += (int)((a >> 5 & 63) * 255 / 63) * k; c[2] += (int)((a & 31) * 255 / 31) * k; } else { c[0] += s[2] * k; c[1] += s[1] * k; c[2] += s[0] * k; }
         }
         o[0] = c[0] >> 16; o[1] = c[1] >> 16; o[2] = c[2] >> 16;
      }
   }
   if (cam.pack(z, &size, b, raw, 3)) return 2;
   mkdir(SHOTS, 0777); shot_name(name, sizeof(name), SHOTS, "png"); snprintf(part, sizeof(part), "%s.new", name); if ((f = open(part, O_WRONLY | O_CREAT | O_TRUNC, 0666)) < 0) return 3;
   put32(put32(head, W), H); head[8] = 8; head[9] = 2; head[10] = head[11] = head[12] = 0;
   ok = write(f, "\x89PNG\r\n\x1a\n", 8) == 8 && png_part(f, "IHDR", head, 13) && png_part(f, "IDAT", z, (uint32_t)size) && png_part(f, "IEND", NULL, 0) && !fsync(f); if (close(f)) ok = 0; if (!ok || rename(part, name)) { unlink(part); card_settle(); return 4; } card_settle(); return 0;
}
/* the picture is taken when the buttons go down, and saved when they come up again: held for longer, they mean a recording */
static unsigned char *taken; static struct fb_var_screeninfo taken_v; static int taken_no;
static void shot_take(void)
{
   struct fb_var_screeninfo v; struct fb_fix_screeninfo x; int f; size_t size, at; unsigned char *m, *copy = NULL;
   free(taken); taken = NULL; taken_no = 0; if (film_on()) return;
   if (!cam.pack) { void *z = dlopen("libz.so.1", RTLD_NOW); if (z) { *(void **)&cam.pack = dlsym(z, "compress2"); *(void **)&cam.crc = dlsym(z, "crc32"); } }
   if (cam.pack && cam.crc && (f = open("/dev/fb0", O_RDWR)) >= 0)
   {
      if (!ioctl(f, FBIOGET_VSCREENINFO, &v) && !ioctl(f, FBIOGET_FSCREENINFO, &x) && (v.bits_per_pixel == 16 || v.bits_per_pixel == 32) && v.xres && v.yres && v.xres <= 1920 && v.yres <= 1920)
      {
         size = (size_t)v.xres * v.yres * (v.bits_per_pixel / 8); at = (size_t)v.yoffset * v.xres_virtual * (v.bits_per_pixel / 8);
         if (v.xres == v.xres_virtual && at + size <= x.smem_len && (m = mmap(NULL, x.smem_len, PROT_READ, MAP_SHARED, f, 0)) != MAP_FAILED) { if ((copy = malloc(size))) { size_t i, n; if (!turned) memcpy(copy, m + at, size); else if (v.bits_per_pixel == 32) for (n = size / 4, i = 0; i < n; i++) ((uint32_t *)copy)[i] = ((uint32_t *)(m + at))[n - 1 - i]; else for (n = size / 2, i = 0; i < n; i++) ((uint16_t *)copy)[i] = ((uint16_t *)(m + at))[n - 1 - i]; } munmap(m, x.smem_len); }
      }
      close(f);
   }
   if (!copy) taken_no = errno ? errno : EIO; taken = copy; taken_v = v;
}
static void shot_keep(void)
{
   unsigned char *copy = taken; struct fb_var_screeninfo v = taken_v; int pid; taken = NULL;
   if (film_on()) { free(copy); toast("camera", "Not during a film", "The film is not in the screen's memory"); return; }
   if (!copy) { note("screenshot: cannot read the screen (%s)", strerror(taken_no)); toast("camera", "The screenshot failed", NULL); return; }
   if (!(pid = fork())) { if (nice(12)) {} _exit(shot_save(copy, &v)); }
   free(copy); if (pid < 0) { note("screenshot: %s", strerror(errno)); toast("camera", "The screenshot failed", NULL); } else { cam.pid = pid; cam.since = now; }
}

/* ---- R2 + Start held down: a recording of the screen and the sound, made by a program of its own (port/record) */
#define RECS "/mnt/sdcard/retroarch/recordings/"
#define REC_ON "/tmp/rec.on"
static struct { int pid, menu, again, ending; uint32_t since, next, away; obj *dot; } rec;
static sf_see_t *see;      /* for the recorder, see see_tell */
static int shots;
static void rec_start(int quiet)
{
   char name[500]; int pid, i; FILE *h; if (rec.pid || card.gone) return;
   if (film_on()) { toast("camera", "Not during a film", "The film is not in the screen's memory"); return; }
   mkdir(RECS, 0777); shot_name(name, sizeof(name), RECS, "avi");
   if (!see) { int d = open(SF_SEE_FILE, O_RDWR | O_CREAT | O_CLOEXEC, 0666); if (d >= 0 && !ftruncate(d, sizeof(*see))) { see = mmap(NULL, sizeof(*see), PROT_READ | PROT_WRITE, MAP_SHARED, d, 0); if (see == MAP_FAILED) see = NULL; } if (d >= 0) close(d); }
   if (see) { see->n = 0; see->turned = turned; see->mark = SF_SEE_MARK; }
   if (!(pid = fork()))
   {
      int d = open("/tmp/osd.log", O_WRONLY | O_CREAT | O_APPEND, 0666); if (d >= 0) dup2(d, 2); for (i = 3; i < 256; i++) close(i); setenv("LD_LIBRARY_PATH", "/lib:/usr/lib", 1);
      execl("/mnt/sdcard/retroarch/menu/record", "record", name, in_menu ? "menu" : "game", (char *)NULL); _exit(9);
   }
   if (pid < 0) { toast("camera", "The recording failed", NULL); return; }
   rec.pid = pid; rec.menu = in_menu; rec.since = now; rec.again = rec.ending = 0; if ((h = fopen(REC_ON, "w"))) { fprintf(h, "%d\n", pid); fclose(h); }
   note("recording %s", name); if (!quiet) toast("camera", "Recording", "Hold R2 + Start to stop");
}
static void rec_stop(int again) { if (!rec.pid) return; rec.again = again; rec.ending = 1; kill(rec.pid, SIGTERM); }
/* Away from the menu: a game, or only its photos, music and books, which say "menu 1" themselves a moment later? RetroArch opened by itself leaves no note, so that takes a little longer to be sure of */
static int in_game(void)
{
   char l[200] = ""; FILE *h; if (!rec.away) rec.away = now | 1;
   if (!(h = fopen("/tmp/front_run", "r"))) return (int32_t)(now - rec.away) > 2500; if (fgets(l, sizeof(l), h)) {} fclose(h); return strstr(l, "cores/") != NULL;
}
static void rec_watch(void)
{
   int s;
   if (rec.pid && waitpid(rec.pid, &s, WNOHANG))
   {
      int again = rec.again; char l[60]; uint32_t sec = (now - rec.since) / 1000; rec.pid = 0; unlink(REC_ON); s = WIFEXITED(s) ? WEXITSTATUS(s) : 99; note("recording ended: %d after %u s", s, sec);
      if (s == 7) again = 1;
      if (!s || s >= 6) { if (s < 9) shots++; }
      if (again && (!s || s == 2 || s == 7)) { rec_start(1); return; }
      snprintf(l, sizeof(l), "%u:%02u, in Album, Recordings", sec / 60, sec % 60);
      if (!s) toast("camera", "Recording saved", l); else if (s == 6) toast("camera", "Recording saved", "It stopped: the card is full"); else if (s == 3) toast("camera", "Cannot record", "The card may be full"); else toast("camera", "The recording failed", s == 4 ? "Could not write to the card" : NULL);
   }
   if (in_menu) rec.away = 0;
   if (rec.pid && rec.menu != in_menu && now - rec.since > 800 && (in_menu || in_game())) { rec.menu = in_menu; kill(rec.pid, in_menu ? SIGUSR1 : SIGUSR2); note("recording goes on in the %s", in_menu ? "menu" : "game"); }      /* one file for all of it; only the size of its pictures changes */
   if (rec.pid && !card.gone && (int32_t)(now - rec.next) >= 0)
   {
      rec.next = now + 500;
      if (film_on()) { if (now - rec.since > 1000) rec_stop(0); }
      else if (!bat.charging && bat.percent >= 0 && bat.percent <= 2 && now > 25000) rec_stop(0);      /* save it while there is still power */
   }
   if (rec.pid && !card_box) { if (!rec.dot) { colour c = { 0xffff3b30 }; rec.dot = plain(lv_disp_get_layer_top(NULL), 18, 18, 14, 14, 7, 230); lv_obj_set_style_bg_color(rec.dot, c, 0); } }
   else if (rec.dot) { lv_obj_del(rec.dot); rec.dot = NULL; }
}
static void joy_find(void)      /* the buttons may only be published some time after this starts */
{
   static uint32_t next; static int tries; int id; key_t k; if (joy || (tries && (int32_t)(now - next) < 0)) return; next = now + 1000; tries++;
   if ((k = ftok("/tmp/joy_key", 'a')) != -1 && (id = shmget(k, 4, 0666)) >= 0) { joy = shmat(id, NULL, SHM_RDONLY); if (joy == (void *)-1) joy = NULL; }
   if (joy) note("buttons found, try %d", tries);
}
#define HOLD_REC 900
static void shot_watch(void)
{
   int s, both = joy && (*joy & 0x208) == 0x208, r;
   if (cam.pid && (r = waitpid(cam.pid, &s, WNOHANG))) { cam.pid = 0; s = r > 0 && WIFEXITED(s) ? WEXITSTATUS(s) : r < 0 ? 0 : 99; note("screenshot: %d after %u ms", s, now - cam.since); if (s) toast("camera", "The screenshot failed", s == 3 || s == 4 ? "The card may be full" : NULL); else { shots++; toast("camera", "Screenshot saved", "Album, Screenshots"); } }
   {
      static uint32_t down_at; static int waits;
      if (both && !cam.down && !card.gone) { down_at = now; waits = 1; if (!cam.pid) shot_take(); }
      if (both && waits && now - down_at >= HOLD_REC) { waits = 0; free(taken); taken = NULL; if (rec.pid) rec_stop(0); else rec_start(0); }
      if (!both && waits) { waits = 0; if (!cam.pid && !card.gone) shot_keep(); }
   }
   cam.down = both;
}

static sf_music_t *music_there(void)      /* the player, also while it is paused */
{
   static sf_music_t *m; static uint32_t next, alive_at; static int alive, pid;
   if (!m) { if ((int32_t)(now - next) < 0) return NULL; next = now + 1000; if (!(m = sf_music_map(0))) return NULL; }
   if (!m->pid) return NULL;
   if (pid != m->pid || now - alive_at > 1000) { pid = m->pid; alive = sf_music_alive(m); alive_at = now; }      /* a new player is asked at once: what was true of the one before must not count against it */
   if (!alive) { m->pid = 0; return NULL; }
   return m;
}
/* ---- the volume buttons together with a shoulder button.
 *   L2: the music's own volume, always      L1: next song, the one before      R1: pause, stop      (L1 and R1 only while there is music)
 * cubevol asks its volume buttons by number, just before it comes here; meanwhile it gets a number that is never pressed, and the buttons are ours.
 * It has two shoulder pins for brightness and does not tell them apart. One is R2. The other is L2, which on the user's console never shows up in the buttons word: no program or game could see it.
 * So L2 is read from its pin, and that pin is given to cubevol's button scan as well, once it was seen pressed while the scan did not notice */
#define SHOULDER_PIN ((volatile int *)0x44abe0)              /* both change the brightness */
#define SCAN_R2      (*(volatile int *)0x44aa88)
#define SCAN_L2      (*(volatile int *)0x44aa8c)
#define VOLUME_PIN ((volatile int *)0x44abe8)                /* less, more */
#define PIN_READ   ((int (*)(unsigned))0x4084ac)             /* 0 = pressed */
#define BARS_AWAY  ((void (*)(void))0x406830)                /* takes away cubevol's own volume or brightness bar */
#define NO_PIN 255
#define TUNE_FILE "/mnt/sdcard/retroarch/menu/music.txt"
static struct { int taken, pin[2], want, kept; uint32_t shown_at, set_at, next; obj *box, *fill; } tune = { .want = 100, .kept = -1 };
static void tune_set(int v) { tune.want = v < 0 ? 0 : v > 100 ? 100 : v; tune.set_at = now | 1; tune.next = 0; }
static void tune_bar(void)
{
   int h = 192 * tune.want / 100; colour c = { 0xffffffff }; tune.shown_at = now; if (asleep || card_box) return;
   if (!tune.box) { tune.box = picture(lv_disp_get_layer_top(NULL), &pic_tunebar, 805, 118); tune.fill = plain(tune.box, 12, 41, 8, 8, 4, 255); lv_obj_set_style_bg_color(tune.fill, c, 0); }
   lv_obj_set_size(tune.fill, 8, h); lv_obj_set_pos(tune.fill, 12, 41 + 192 - h);
}
static void tune_keep(void)      /* one small file, as with the brightness */
{
   FILE *h; int a; if (card.gone) return;
   if (tune.kept < 0 && !tune.set_at) { static uint32_t at; if (now > 20000 || (int32_t)(now - at) < 0) return; at = now + 500; if (!(h = fopen(TUNE_FILE, "r"))) return; if (fscanf(h, "%d", &a) == 1 && a >= 0 && a <= 100) tune.want = tune.kept = a; fclose(h); return; }
   if (!tune.set_at || tune.want == tune.kept || now - tune.set_at < 1500 || tune.taken) return;
   tune.set_at = now | 1; if (!(h = fopen(TUNE_FILE ".new", "w"))) return;
   a = fprintf(h, "%d\n", tune.want) > 0 && !fflush(h) && !fsync(fileno(h)); if (!fclose(h) && a && !rename(TUNE_FILE ".new", TUNE_FILE)) { card_settle(); tune.kept = tune.want; note("music volume kept: %d%%", tune.want); }
}
static int l2_down(void)
{
   static uint32_t alone; static int told; int r2 = SCAN_R2 == SHOULDER_PIN[1], l2 = SHOULDER_PIN[!r2], down = !PIN_READ(l2);
   if (!told) { told = 1; note("pins: shoulders %d %d, scan R2 %d L2 %d, volume %d %d", SHOULDER_PIN[0], SHOULDER_PIN[1], SCAN_R2, SCAN_L2, VOLUME_PIN[0], VOLUME_PIN[1]); }
   if (down && SCAN_L2 != l2) { if (PIN_READ(SCAN_L2)) { if (!alone) alone = now | 1; else if (now - alone > 60) { note("L2 is pin %d, not %d: games can use it now", l2, SCAN_L2); SCAN_L2 = l2; } } } else alone = 0;
   if (!PIN_READ(SHOULDER_PIN[r2])) return 0;      /* with R2 it is brightness */
   return down || (joy && (*joy & 0x300) == 0x100);
}
static void song_order(int kind, int by)      /* 2: L1, 3: R1 */
{
   sf_music_t *m = music_there(); char l[90]; if (!m) return;
   if (kind == 2) { m->cmd = by > 0 ? MC_NEXT : MC_BACK; m->on = 1; return; }
   snprintf(l, sizeof(l), "%.80s", m->title);
   if (by < 0) { m->cmd = MC_QUIT; if (!asleep) toast("note", "Music stopped", l); }
   else { m->on = !m->on; if (!asleep && !m->page) toast("note", m->on ? "Music on" : "Music paused", l); }
}
/* L1 and then R1 quickly: "Music paused" was sent before the player had the next song, so its name comes later */
static void song_name(void)
{
   static uint32_t next; sf_music_t *m; int i; char l[90]; if (!queued || (int32_t)(now - next) < 0) return; next = now + 100;
   for (i = 0; i < queued; i++) if (!strcmp(queue[i].text, "Music paused") || !strcmp(queue[i].text, "Music on")) { if (!(m = music_there()) || !m->title[0]) return; snprintf(l, sizeof(l), "%s", simple(m->title)); if (!strcmp(l, queue[i].small)) return; snprintf(queue[i].small, sizeof(queue[i].small), "%s", l); if (!i && t.box) renew = 1; return; }
}
static void tune_watch(void)
{
   static int kind, had; static uint32_t down_at; uint32_t b = joy ? *joy & 0xf00 : 0; sf_music_t *m; int k = card.gone ? 0 : l2_down() ? 1 : (b == 0x400 || b == 0x800) && music_there() ? b == 0x400 ? 2 : 3 : 0, by;
   if (k && !tune.taken) { tune.pin[0] = VOLUME_PIN[0]; tune.pin[1] = VOLUME_PIN[1]; VOLUME_PIN[0] = VOLUME_PIN[1] = NO_PIN; tune.taken = 1; kind = k; if (had && now - down_at < 300) { had = 0; BARS_AWAY(); } }      /* the buttons word comes a little late: a volume button that went down with the shoulder button still counts */
   by = !PIN_READ(tune.taken ? tune.pin[1] : VOLUME_PIN[1]) - !PIN_READ(tune.taken ? tune.pin[0] : VOLUME_PIN[0]); if (by && !had) down_at = now;
   if (tune.taken)
   {
      if (k && k != kind && !by) kind = k;
      if (k && k == kind && by)
      {
         if (k == 1) { if (tune.box) tune_set(tune.want + by); else { BARS_AWAY(); if (asleep) tune_set(tune.want + by); } tune_bar(); }
         else if (by != had) { if ((m = music_there())) m->chord++; song_order(k, by); }
      }
      else if (!k && !by) { VOLUME_PIN[0] = tune.pin[0]; VOLUME_PIN[1] = tune.pin[1]; tune.taken = 0; }      /* not before the volume button is up too: it must not go on with the main volume */
   }
   had = by;
   if (tune.box && (now - tune.shown_at > 2500 || asleep || card_box)) { lv_obj_del(tune.box); tune.box = NULL; }
   if ((int32_t)(now - tune.next) >= 0) { m = music_there(); tune.next = now + 250; if (m && (tune.kept >= 0 || tune.set_at) && m->volume != tune.want) { m->volume = tune.want; m->loud = sf_music_level(tune.want, m->game); } }
   tune_keep();
}

/* ---- the time, next to the battery icon whenever that shows over a game */
static void clock_watch(void)
{
   static obj *box; static int shown = -1; time_t s = time(NULL); struct tm m; int want = !in_menu && !card_box && bat.percent > 10 /* the red icon flashes, the time should not */ && s > 1735689600 && lv_obj_is_valid(BATTERY_ICON), key;
   if (!want) { if (box) { lv_obj_del(box); box = NULL; } return; }
   gmtime_r(&s, &m); key = m.tm_hour * 60 + m.tm_min; if (box && key == shown) return;
   if (box) lv_obj_del(box);
   { char l[16]; int w; snprintf(l, sizeof(l), "%s%d:%02d", guess ? "~" : "", m.tm_hour, m.tm_min); w = wide(l, lv_font_montserrat_16) + 24; box = plain(lv_disp_get_layer_top(NULL), 771 - w, 12, w, 24, 12, 163); words(box, l, lv_font_montserrat_16, 0xffffffff, 12, 3); shown = key; }
}

/* our menu has a battery of its own, in the same corner */
static void battery_place(void)
{
   static obj *had; static int hidden; obj *o = BATTERY_ICON; if (!lv_obj_is_valid(o)) { had = NULL; return; }
   int hide = in_menu || (layer_on && bat.percent >= 0 && bat.percent <= 10 && !FILLING && now / 1000 & 1);      /* nearly empty: cubevol flashes it by switching the whole layer, which stays on under a message or the red dot. Then the icon itself has to go on and off */
   if (o == had && hidden == hide) return;
   if (hide) lv_obj_add_flag(o, 1); else lv_obj_clear_flag(o, 1);
   had = o; hidden = hide;
}

/* ---- headphones: only say so when it changes */
static void phones_watch(void)
{
   static int had = -1; static uint32_t since; int v = NO_PHONES;
   if (now < 12000 || had < 0) { had = v; since = 0; return; }
   if (v == had) { since = 0; return; }
   if (!since) since = now | 1; else if (now - since > 500) { had = v; since = 0; toast("phones", v ? "Headphones removed" : "Headphones connected", NULL); }
}

/* ---- orders from the menu and scripts */
static int pipe_fd = -1;
static void order(char *l)
{
   char *a = strchr(l, ' '); if (a) *a++ = 0; else a = "";
   if (!strcmp(l, "toast")) { char *b = strchr(a, '|'), *c = NULL; if (b) { *b++ = 0; if ((c = strchr(b, '|'))) *c++ = 0; if (*b) toast(a, b, c); } }
   else if (!strcmp(l, "hush")) hush(a);
   else if (!strcmp(l, "light") && isdigit((unsigned char)*a)) light_set(&light_want, atoi(a));
   else if (!strcmp(l, "cap") && isdigit((unsigned char)*a)) light_set(&light_cap, atoi(a));
   else if (!strcmp(l, "low"))
   {
      low_mode = !strcmp(a, "on") ? 1 : !strcmp(a, "off") ? 2 : 0;
      if (low_mode == 1) { low_why = 0; low_power(1, "Low power mode is on", "Dimmer light, simpler picture"); } else if (low_on && (low_mode == 2 || low_why == 0)) low_power(0, "Low power mode is off", NULL);
   }
   else if (!strcmp(l, "tune") && isdigit((unsigned char)*a)) tune_set(atoi(a));
   else if (!strcmp(l, "dim")) dim = atoi(a);
   else if (!strcmp(l, "sleep")) asleep = atoi(a);
   else if (!strcmp(l, "menu")) { in_menu = atoi(a); dim = asleep = busy = 0; if (!in_menu) busy_ask(); }
   else if (!strcmp(l, "guess")) guess = atoi(a);
   else if (!strcmp(l, "turn")) turn_to(atoi(a) != 0);
   else if (!strcmp(l, "rec")) { if (!strcmp(a, "on")) { if (rec.pid && rec.ending) rec.again = 1; else rec_start(0); } else rec_stop(0); }      /* RetroArch may stop and go on at once, when a game changes its screen */
}
static void orders(void)
{
   static char b[600]; static int n; int k; char *e;
   if (pipe_fd < 0) return;
   while ((k = read(pipe_fd, b + n, sizeof(b) - 1 - n)) > 0) { n += k; b[n] = 0; while ((e = strchr(b, '\n'))) { *e = 0; order(b); n -= e + 1 - b; memmove(b, e + 1, n + 1); } if (n == sizeof(b) - 1) n = 0; }
}
static void report(void)
{
   static char had[128]; static uint32_t next; char l[128]; FILE *h; if ((int32_t)(now - next) < 0) return;
   next = now + 250; snprintf(l, sizeof(l), "bat %d mv %d charge %d low %d light %d card %d base %d menu %d shots %d cap %d tune %d\n", bat.percent, (int)bat.mv, FILLING, low_on, low_on && light_cap < light_want ? light_cap : light_want, !card.gone, light_want, in_menu, shots, light_cap, tune.want);
   if (!strcmp(l, had)) return;
   if ((h = fopen("/tmp/osd.state.new", "w"))) { fputs(l, h); if (!fclose(h) && !rename("/tmp/osd.state.new", "/tmp/osd.state")) strcpy(had, l); }
}

/* ---- in step with cubevol */
static int ready;       /* 0 not yet, 1 working, -1 keep out */
static void begin(void)
{
   struct stat s; int d; ready = -1;
   if (!known_program()) return;
   /* If this ever makes cubevol crash, the console must keep its buttons: after three starts in a short time, keep out */
   if (!stat("/tmp/osd.starts", &s) && s.st_size >= 3) { note("too many starts, keeping out"); return; }
   if ((d = open("/tmp/osd.starts", O_WRONLY | O_CREAT | O_APPEND, 0666)) >= 0) { if (write(d, "x", 1)) {} close(d); }
   mlockall(MCL_CURRENT | MCL_FUTURE);      /* must go on working after the card, where the program came from, is pulled out */
   if (stat("/tmp/osd", &s) || !S_ISFIFO(s.st_mode)) { unlink("/tmp/osd"); mkfifo("/tmp/osd", 0666); }
   pipe_fd = open("/tmp/osd", O_RDWR | O_NONBLOCK | O_CLOEXEC);
   { FILE *h = fopen(REC_ON, "r"); int p = 0; if (h) { if (fscanf(h, "%d", &p) == 1 && p > 1) kill(p, SIGTERM); fclose(h); unlink(REC_ON); } }      /* left over from before a crash */
   note("ready"); ready = 1; { FILE *h = fopen(SF_TURNED, "r"); if (h) { if (fgetc(h) == '1') turn_to(1); fclose(h); } }      /* started again after a crash */
}
static void layer(void)      /* cubevol hides the layer when its own icons are gone, so ours have to keep it up */
{
   int want = t.box || card_box || queued || rec.dot || tune.box;
   if (turn_at) { if (now - turn_at < 200) return; turn_at = 0; layer_on = 0; LAYER_KNOWN = lv_obj_is_valid(BATTERY_ICON) || lv_obj_is_valid(LIGHT_BAR); LAYER_SWITCH(LAYER_KNOWN); }      /* drawn again by now: on only if something is to be seen (1 = cubevol has it on for its own icons) */
   if (want) { if (!layer_on || LAYER_KNOWN) { LAYER_SWITCH(1); LAYER_KNOWN = 0; layer_on = 1; } }
   else if (layer_on) { layer_on = 0; if (!LAYER_KNOWN) LAYER_SWITCH(0); }
}
/* ---- for the recorder: the places where something stands on this layer */
static void see_find(obj *of, sf_see_t *n, int deep)
{
   uint32_t i, k = lv_obj_get_child_cnt(of);
   for (i = 0; i < k && n->n < 8; i++)
   {
      obj *o = lv_obj_get_child(of, i); area a; int x, y, r, b; if (!o || lv_obj_has_flag(o, 1)) continue;
      lv_obj_get_coords(o, &a); x = a.x1 < 0 ? 0 : a.x1; y = a.y1 < 0 ? 0 : a.y1; r = a.x2 >= W ? W : a.x2 + 1; b = a.y2 >= H ? H : a.y2 + 1; if (r <= x || b <= y) continue;
      if ((r - x) * (b - y) > W * H / 2 && deep < 3 && o != card_box) { see_find(o, n, deep + 1); continue; }      /* only holds others */
      if (o == rec.dot) n->dot = 1; n->at[n->n].x = x; n->at[n->n].y = y; n->at[n->n].w = r - x; n->at[n->n++].h = b - y;
   }
}
static void see_tell(void)
{
   sf_see_t n; if (!see) return;
   memset(&n, 0, sizeof(n)); if (rec.pid && !asleep) { see_find(lv_disp_get_scr_act(NULL), &n, 0); see_find(lv_disp_get_layer_top(NULL), &n, 0); see_find(lv_disp_get_layer_sys(NULL), &n, 0); }
   if (n.n == see->n && n.dot == see->dot && turned == see->turned && !memcmp(n.at, see->at, sizeof(n.at))) return;
   see->turn++; memcpy(see->at, n.at, sizeof(n.at)); see->dot = n.dot; see->turned = turned; see->n = n.n;
}
uint32_t lv_timer_handler(void)
{
   static uint32_t (*next)(void); static uint32_t healthy; if (!next) next = (uint32_t (*)(void))dlsym(RTLD_NEXT, "lv_timer_handler");
   if (!ready) begin();
   if (ready > 0)
   {
      now = clock_ms(); if (!healthy) healthy = now | 1; else if (healthy != 1 && now - healthy > 60000) { if (truncate("/tmp/osd.starts", 0)) {} healthy = 1; }
      if (joy && *joy & 0xffff && dim) dim = 0;
      orders(); card_watch(); battery_watch(); phones_watch(); light_keep(); light_watch(); joy_find(); shot_watch(); rec_watch(); tune_watch(); song_name(); messages(); clock_watch(); battery_place(); report(); layer();
   }
   if (ready > 0 && asleep && !card.gone && !t.box) usleep(60000);      /* the screen is off: a button may take a moment longer to be noticed */
   if (ready > 0) { uint32_t wait = next(); see_tell(); return wait; }
   return next();
}
__attribute__((constructor)) static void loaded(void) { unsetenv("LD_PRELOAD"); }
