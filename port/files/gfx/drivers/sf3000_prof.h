/*  Where does the processor's time go? Licensed under the GNU GPL, version 3 or later.
 *
 *  With SF3000_PROFILE set, a timer interrupts the program every few
 *  milliseconds of processor time and notes which instruction it was at.
 *  The counts go to the log with the speed report; port/prof.py turns the
 *  addresses into function names on the PC. */
#ifndef SF3000_PROF_H
#define SF3000_PROF_H

#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/time.h>
#include <ucontext.h>

#define PROF_SLOTS  4096
#define PROF_SHIFT  5            /* 32 bytes of code share a counter */

static volatile uint32_t prof_key[PROF_SLOTS];
static volatile uint32_t prof_num[PROF_SLOTS];
static volatile uint32_t prof_total, prof_game, prof_lost;
static volatile int prof_hold;
static bool prof_on, prof_maps_due;

/* PlayStation code that Lightrec has translated lives in this 8 MB buffer */
static bool prof_is_game(uint32_t pc)
{
   return (pc >= 0x00800000 && pc < 0x01000000)
       || (pc >= 0x10800000 && pc < 0x11000000);
}

static void prof_tick(int sig, siginfo_t *info, void *context)
{
   uint32_t pc, key, h;
   int tries;

   if (prof_hold)
      return;
#if defined(__mips__)
   pc = (uint32_t)((ucontext_t*)context)->uc_mcontext.pc;
#else
   pc = 0;
#endif
   prof_total++;
   if (prof_is_game(pc))
   {
      prof_game++;
      return;
   }
   key = (pc >> PROF_SHIFT) + 1;
   h   = (key * 2654435761u) >> 20;
   for (tries = 0; tries < 32; tries++, h = (h + 1) & (PROF_SLOTS - 1))
   {
      if (!prof_key[h])
         prof_key[h] = key;
      if (prof_key[h] == key)
      {
         prof_num[h]++;
         return;
      }
   }
   prof_lost++;
}

static void prof_reset(void)
{
   prof_hold  = 1;
   memset((void*)prof_key, 0, sizeof(prof_key));
   memset((void*)prof_num, 0, sizeof(prof_num));
   prof_total = prof_game = prof_lost = 0;
   prof_hold  = 0;
}

static void prof_start(void)
{
   struct sigaction act;
   struct itimerval every = { { 0, 4000 }, { 0, 4000 } };

   if (!getenv("SF3000_PROFILE"))
      return;
   prof_reset();
   memset(&act, 0, sizeof(act));
   act.sa_sigaction = prof_tick;
   act.sa_flags     = SA_SIGINFO | SA_RESTART;
   sigemptyset(&act.sa_mask);
   sigaction(SIGPROF, &act, NULL);
   setitimer(ITIMER_PROF, &every, NULL);
   prof_on = prof_maps_due = true;
}

static void prof_stop(void)
{
   struct itimerval off;
   if (!prof_on)
      return;
   memset(&off, 0, sizeof(off));
   setitimer(ITIMER_PROF, &off, NULL);
   signal(SIGPROF, SIG_IGN);   /* one may still be on its way */
   prof_on = false;
}

static void prof_report(void)
{
   char line[256];
   unsigned i, n = 0;

   if (!prof_on)
      return;
   prof_hold = 1;
   if (prof_maps_due)
   {
      FILE *f = fopen("/proc/self/maps", "r");
      while (f && fgets(line, sizeof(line), f))
         if (strstr(line, "r-xp") || strstr(line, "rwxp"))
            fprintf(stderr, "[prof] map %s", line);
      if (f)
         fclose(f);
      prof_maps_due = false;
   }
   fprintf(stderr, "[prof] samples %u game %u lost %u\n",
         (unsigned)prof_total, (unsigned)prof_game, (unsigned)prof_lost);
   for (i = 0; i < PROF_SLOTS; i++)
      if (prof_num[i])
         fprintf(stderr, "%s%x:%u", (n++ % 24) ? " " : (n > 1 ? "\n[prof] at " : "[prof] at "),
               (unsigned)((prof_key[i] - 1) << PROF_SHIFT), (unsigned)prof_num[i]);
   if (n)
      fprintf(stderr, "\n");
   prof_reset();
}

#endif
