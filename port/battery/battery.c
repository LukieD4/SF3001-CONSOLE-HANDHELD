/* Battery icon pop-up for the stock 'cubevol' service (firmware v1.50).
 *
 * The stock main loop calls draw(level, show) about 50 times a second. patch.py points that call here instead.
 * level: 1 = red bar (about 10%), 2..5 = 25, 50, 75, 100%, 6 = charging, 0 = not measured yet.
 *
 *  - reaching a lower level, starting up, plugging in and unplugging: show for 5 seconds
 *  - reaching a higher level while charging: that level and the charging icon in turn, a second each, for 5 seconds
 *  - level 1: on for a second, off for a second
 *  - volume or brightness bar on screen: show, as the stock service does in its own games
 */
typedef unsigned int u32;

extern void draw(int level, int show);  /* stock: creates, updates or removes the icon */
extern int  bar_on_screen(int one);     /* stock: is the volume or brightness bar up? */
extern int  read(int fd, void *data, u32 len);
extern int  battery_fd;                 /* stock: /dev/check_adc1, already open */

extern struct
{
   u32 started, pop_at, last_plug, flash_at;
   int popping, plugged, lowest;
   u32 plug_at, rise_at;
   int average, top, milestone;         /* while plugged in: smoothed reading, highest level so far, level being shown */
} s;                                    /* zeroed memory after the stock variables */

#define SHOW_MS    5000
#define FLASH_MS   1000
#define SETTLE_MS  1000                 /* the charger takes half a second to be noticed */
#define JUMP_MS   10000                 /* plugging in lifts the reading at once: that is no milestone */
#define HOLD_MS   20000                 /* a higher level has to last this long, as in the stock service */
#define UNPLUG_MS 30000                 /* the charging signal drops out now and then while plugged in */

static inline u32 now_ms(void)
{
   struct { int sec, nsec; } t = { 0, 0 };
   register int a0 __asm__("$4") = 1;   /* CLOCK_MONOTONIC */
   register void *a1 __asm__("$5") = &t;
   register int v0 __asm__("$2") = 4263; /* clock_gettime */
   register int a3 __asm__("$7");
   __asm__ volatile("syscall" : "+r"(v0), "=r"(a3) : "r"(a0), "r"(a1)
         : "$1", "$3", "$8", "$9", "$10", "$11", "$12", "$13", "$14", "$15", "$24", "$25", "hi", "lo", "memory");
   return (u32)t.sec * 1000 + (u32)t.nsec / 1000000;
}

/* While charging, the stock service only says "charging", so measure the level here, with its own limits */
static int charge_level(void)
{
   unsigned char raw = 0;
   int mv;
   if (battery_fd < 0 || read(battery_fd, &raw, 1) != 1)
      return 0;
   if (!s.average)
      s.average = raw << 8;
   s.average += ((raw << 8) - s.average) / 64;   /* settles in a second or two */
   mv = ((s.average + 128) >> 8) * 1890 / 241;
   return mv >= 1280 ? 5 : mv >= 1210 ? 4 : mv >= 1140 ? 3 : mv >= 1070 ? 2 : 1;
}

void battery(int level, int unused)
{
   u32 now = now_ms();
   int show;
   (void)unused;

   if (!s.started)
      s.started = now ? now : 1;
   if (level < 1 || level > 6 || now - s.started < SETTLE_MS)
      return;

   if (level == 6)
   {
      s.last_plug = now;
      if (!s.plugged)
      {
         s.plugged = s.popping = 1;
         s.pop_at  = s.plug_at = now;
         s.top     = s.average = s.milestone = 0;
      }
   }
   else if (s.plugged && now - s.last_plug >= UNPLUG_MS)
      s.plugged = s.lowest = 0;

   if (s.plugged)
   {
      int now_at = charge_level();
      if (!s.top || now - s.plug_at < JUMP_MS)
         s.top = now_at;
      if (now_at <= s.top)
         s.rise_at = now;
      else if (now - s.rise_at >= HOLD_MS)
      {
         s.top     = s.milestone = now_at;
         s.popping = 1;
         s.pop_at  = now;
      }
   }

   /* Only a new low counts: the voltage recovers a little whenever the console has less to do */
   if (!s.plugged && (!s.lowest || level < s.lowest))
   {
      s.lowest  = level;
      s.popping = 1;
      s.pop_at  = s.flash_at = now;
   }
   if (s.popping && now - s.pop_at >= SHOW_MS)
      s.popping = s.milestone = 0;

   if (s.plugged)
      level = s.milestone && !((now - s.pop_at) / FLASH_MS & 1) ? s.milestone : 6;
   show = level == 1 ? !((now - s.flash_at) / FLASH_MS & 1) : s.popping;
   draw(level, show || bar_on_screen(1));
}
