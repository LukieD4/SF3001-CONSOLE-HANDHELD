/*  SF3000: music that goes on while other programs run.
 *  Licensed under the GNU GPL, version 3 or later.
 *
 *  A small player program decodes the song into this piece of shared memory (48000 Hz, 16-bit, stereo).
 *  Only one program at a time can have the sound device, so whichever has it (our menu, the media program,
 *  RetroArch) takes the music from here and adds it to its own sound. When nobody takes any, the song waits.
 */
#ifndef SF3000_MUSIC_H
#define SF3000_MUSIC_H
#include <errno.h>
#include <fcntl.h>
#include <signal.h>
#include <stddef.h>
#include <stdint.h>
#include <sys/mman.h>
#include <sys/stat.h>
#include <sys/types.h>
#include <unistd.h>

#define SF_MUSIC_FILE  "/tmp/music.shm"
#define SF_MUSIC_MAGIC 0x31535553
#define SF_MUSIC_RING  (128 << 10)   /* samples, 2.7 seconds */
#define SF_MUSIC_KEEP  8192          /* already played, kept for the music page's dancing bars */
enum { MC_NONE, MC_NEXT, MC_BACK, MC_SEEK, MC_PLAY, MC_QUIT };

typedef struct
{
   uint32_t magic;
   volatile int32_t pid;                 /* the player, 0 = none */
   volatile uint32_t in, out;            /* samples put in by the player, taken out by whoever has the sound device */
   volatile int32_t on, hold;            /* playing or paused; hold: the player is changing what is in the store */
   volatile int32_t loud;                /* in games: 0..256, 0 = wait until the game is closed */
   volatile int32_t page;                /* the music page is on the screen */
   volatile int32_t shuffle, repeat;     /* repeat: 0 no, 1 all, 2 this song */
   volatile int32_t told, failed;
   volatile int32_t cmd; volatile float cmd_to;     /* MC_SEEK: seconds, MC_PLAY: 1 = in any order. 'ask' = the file */
   volatile uint32_t start;              /* 'out' was here at 'from' seconds into the song */
   volatile float from, length;
   volatile uint32_t song;               /* goes up with every song */
   volatile int32_t index, count;
   char path[900], ask[900], title[160], artist[160], album[148];
   volatile int32_t chord;               /* goes up when osd.so used L1 or R1 together with the volume buttons: that press is not for the program on the screen */
   volatile int32_t volume;              /* L2 + volume: 0..100, kept in menu/music.txt by osd.so */
   volatile int32_t game;                /* the setting "Music in games": 0..256. loud = both together */
   int16_t s[SF_MUSIC_RING][2];
} sf_music_t;
#define SF_MUSIC_HEAD offsetof(sf_music_t, s)

/* the ear hears a tenth of the loudness as half of it, so the lower half of the bar goes in small steps */
static __attribute__((unused)) int sf_music_level(int volume, int most) { volume = volume < 0 ? 0 : volume > 100 ? 100 : volume; return (most * volume * volume + 9999) / 10000; }

/* whole = 0: only the part before the sound */
static __attribute__((unused)) sf_music_t *sf_music_map(int whole)
{
   struct stat st; void *p = MAP_FAILED; int d = open(SF_MUSIC_FILE, O_RDWR | O_CLOEXEC);
   if (d < 0) return NULL;
   if (!fstat(d, &st) && st.st_size >= (off_t)sizeof(sf_music_t))
      p = mmap(NULL, whole ? sizeof(sf_music_t) : SF_MUSIC_HEAD, PROT_READ | PROT_WRITE, MAP_SHARED, d, 0);
   close(d);
   if (p == MAP_FAILED) return NULL;
   if (((sf_music_t*)p)->magic != SF_MUSIC_MAGIC) { munmap(p, whole ? sizeof(sf_music_t) : SF_MUSIC_HEAD); return NULL; }
   return (sf_music_t*)p;
}
static __attribute__((unused)) int sf_music_alive(const sf_music_t *m) { int p = m ? m->pid : 0; return p > 0 && (!kill(p, 0) || errno == EPERM); }

/* Adds up to n samples to what is already in 'to'. run = 0 fades out and stops taking. Returns how many were added.
 * Starting and stopping fade over a hundredth of a second, so that they do not click. */
static __attribute__((unused)) int sf_music_take(sf_music_t *m, int16_t (*to)[2], int n, int loud, int run, int *gain)
{
   uint32_t at = m->out, have = m->in - at; int i, g = *gain, on = run && m->on && !m->hold && loud > 0;
   if (!on && !g) return 0;
   __sync_synchronize();
   if (have > SF_MUSIC_RING) have = 0;
   if ((int)have < n) n = (int)have;
   if (!n) { *gain = 0; return 0; }
   for (i = 0; i < n && (on || g); i++, at++)
   {
      const int16_t *s = m->s[at & (SF_MUSIC_RING - 1)]; int k, a, b;
      if (!on) g = g > 2 ? g - 2 : 0; else if (g < 1024) g += 2;
      k = loud * g >> 8; a = to[i][0] + (s[0] * k >> 10); b = to[i][1] + (s[1] * k >> 10);
      to[i][0] = a > 32767 ? 32767 : a < -32768 ? -32768 : a; to[i][1] = b > 32767 ? 32767 : b < -32768 ? -32768 : b;
   }
   *gain = g; __sync_synchronize(); m->out = at;
   return i;
}
#endif
