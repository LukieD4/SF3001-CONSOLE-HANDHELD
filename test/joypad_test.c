/* the real button driver, fed with made-up button words */
#include <stdio.h>
#include "input/input_driver.h"
extern input_device_driver_t sf3000_joypad;
#define SF3000_CLOCK
static unsigned tick = 5000; static unsigned sf3000_clock(void) { return tick; }
#include "input/drivers_joypad/sf3000_joypad.c"
uint64_t lifecycle_state; bool input_autoconfigure_connect(const char *a, const char *b, const char *c, const char *d, unsigned e, unsigned f, unsigned g) { return true; } void RARCH_LOG(const char *f, ...) {} void RARCH_WARN(const char *f, ...) {} static bool other_way; bool sf3000_turned(void) { return other_way; }
int main(void)
{
   static uint32_t w; unsigned s = 1u << RETRO_DEVICE_ID_JOYPAD_START, r = 1u << RETRO_DEVICE_ID_JOYPAD_R2; int i, bad = 0; pad_word = &w;
   static const struct { uint32_t in; int start, r2; const char *what; } t[] = { { 8, 1, 0, "Start alone" }, { 0, 0, 0, "nothing" }, { 0x200, 0, 1, "R2 alone" }, { 0x208, 0, 1, "R2 then Start" }, { 8, 0, 0, "R2 let go first" }, { 0, 0, 0, "both up" }, { 8, 1, 0, "Start works again" }, { 9, 0, 0, "Start + Select" } };
   for (i = 0; i < 8; i++) { w = t[i].in; sf3000_joypad_poll(); int a = !!(pad_state & s), b = !!(pad_state & r), ok = a == t[i].start && b == t[i].r2; bad += !ok; printf("%-18s start %d R2 %d %s\n", t[i].what, a, b, ok ? "ok" : "WRONG"); }
   for (w = 0, i = 0; i < 3; i++) { tick += 500; sf3000_joypad_poll(); }      /* let go of everything */
   static const struct { uint32_t in, song, out; const char *what; } u[] = { { 0x801, 1, 0x801, "Select + R: the game's" }, { 0, 1, 0, "up" }, { 0x800, 1, 0x800, "R alone" }, { 0, 1, 0, "up" }, { 1, 1, 1, "Select" }, { 0x401, 1, 0x401, "Select + L" }, { 0, 1, 0, "both up" }, { 0x2001, 1, 0x2001, "Select + A" }, { 0, 1, 0, "up" }, { 0x100, 1, 0x100, "L2" }, { 0, 1, 0, "up" }, { 9, 1, 0, "Start + Select" } };
   for (i = 0; i < 12; i++) { unsigned want = 0; int k; for (k = 0; k < 16; k++) if (u[i].out >> k & 1) want |= 1u << sf3000_bit_to_retro[k]; w = u[i].in; sf3000_joypad_poll(); bad += pad_state != want; printf("%-22s %04x %s\n", u[i].what, pad_state, pad_state == want ? "ok" : "WRONG"); }
   {  /* Start + Select: "ms:word" steps, then what RetroArch got. T = menu, Q = quit; g = the game saw Start or Select */
      static const struct { const char *what, *want; struct { int ms; uint32_t in; } s[5]; } v[] = {
         { "tap", "T", { { 300, 9 }, { 300, 0 } } }, { "hold 1.5 s", "Q", { { 1500, 9 }, { 300, 0 } } }, { "hold 3 s: only once", "Q", { { 3000, 9 }, { 300, 0 } } },
         { "Start, both, Start, up", "gT", { { 100, 8 }, { 200, 9 }, { 400, 8 }, { 300, 0 } } }, { "hold, then a tap", "QT", { { 1200, 9 }, { 200, 0 }, { 200, 9 }, { 300, 0 } } },
         { "Start alone, long", "g", { { 2000, 8 }, { 300, 0 } } }, { "0.9 s is a tap", "T", { { 900, 9 }, { 300, 0 } } }, { "both with R2: a screenshot", "g", { { 500, 0x209 }, { 300, 0 } } }, { "two taps", "TT", { { 100, 9 }, { 200, 0 }, { 100, 9 }, { 200, 0 } } } };
      for (w = 0, i = 0; i < 3; i++) { tick += 500; sf3000_joypad_poll(); }
      for (i = 0; i < (int)(sizeof(v) / sizeof(*v)); i++)
      {
         char got[20] = ""; int k, j, seen = 0; uint64_t had = 0; unsigned both = 1u << RETRO_DEVICE_ID_JOYPAD_START | 1u << RETRO_DEVICE_ID_JOYPAD_SELECT;
         for (k = 0; k < 5 && v[i].s[k].ms; k++) for (j = 0; j < v[i].s[k].ms; j += 10)
         {
            tick += 10; w = v[i].s[k].in; sf3000_joypad_poll(); if (pad_state & both && !seen) { seen = 1; strcat(got, "g"); }
            if (BIT64_GET(lifecycle_state, RARCH_MENU_TOGGLE) && !(had & 1)) strcat(got, "T");
            if (BIT64_GET(lifecycle_state, RARCH_QUIT_KEY) && !(had & 2)) strcat(got, "Q");
            had = !!BIT64_GET(lifecycle_state, RARCH_MENU_TOGGLE) | !!BIT64_GET(lifecycle_state, RARCH_QUIT_KEY) << 1;
         }
         bad += !!strcmp(got, v[i].want) + !!had; printf("%-28s %-4s %s\n", v[i].what, got, strcmp(got, v[i].want) || had ? "WRONG" : "ok");
      }
   }
   {      /* back from the console's menu: Start is still held from "Resume: press START" */
      static const struct { uint32_t in; int start; const char *what; } g[] = { { 8, 0, "back, Start still held" }, { 0x2008, 0, "A as well, Start still held" }, { 0, 0, "all let go" }, { 8, 1, "Start again: for the game" }, { 0, 0, "nothing" } };
      pad_hush_all = true; pad_both_since = 0; pad_hush_both = false;
      for (i = 0; i < (int)(sizeof(g) / sizeof(*g)); i++) { w = g[i].in; tick += 16; sf3000_joypad_poll(); { int got = (pad_state & s) != 0, any = pad_state != 0, ok = got == g[i].start && any == got; printf("%s %s\n", ok ? "ok  " : "BAD ", g[i].what); bad += !ok; } }
   }
   {  /* the console the other way up: only the D-pad turns */
      static const struct { uint32_t in, out; const char *what; } d[] = { { 0x10, 0x40, "up is down" }, { 0x40, 0x10, "down is up" }, { 0x80, 0x20, "left is right" }, { 0x20, 0x80, "right is left" }, { 0x30, 0xc0, "a corner" }, { 0x2000, 0x2000, "A stays" }, { 0x8, 0x8, "Start stays" }, { 0x400, 0x400, "L stays" } };
      other_way = true; sf3000_joypad_init(NULL); w = 0; for (i = 0; i < 3; i++) { tick += 500; sf3000_joypad_poll(); }
      for (i = 0; i < 8; i++) { unsigned want = 0; int k, ok; for (k = 0; k < 16; k++) if (d[i].out >> k & 1) want |= 1u << sf3000_bit_to_retro[k]; w = d[i].in; tick += 20; sf3000_joypad_poll(); ok = pad_state == want; bad += !ok; printf("turned: %-16s %s\n", d[i].what, ok ? "ok" : "WRONG"); w = 0; tick += 20; sf3000_joypad_poll(); }
   }
   return bad;
}
