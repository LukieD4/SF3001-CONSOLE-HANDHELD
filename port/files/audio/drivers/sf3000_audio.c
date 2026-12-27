/*  RetroArch - A frontend for libretro.
 *  SF3000 (HiChip HC16xx) audio driver.
 *  Licensed under the GNU GPL, version 3 or later.
 *
 *  Sound goes to the vendor's /dev/auddec as packets of raw 16-bit stereo.
 *  The packet format and ioctls were learned from DataFrogSF3000-SDK (MIT).
 *
 *  The device does not report how much it still has to play, so that is
 *  worked out from the clock: frames sent, minus time passed.
 *
 *  Unlike that SDK, this driver never touches the amplifier pins through
 *  /dev/mem: they differ between boards, and the stock menu has already
 *  switched the amplifier on by the time RetroArch starts.
 *
 *  Music that was started in our own menu goes on here: it is added to the
 *  game's sound. While the game sends nothing (its menu is open), or too
 *  little (it runs slowly), a small thread keeps the music going by itself.
 *  While something is being recorded, a copy of all sound goes to the recorder (sf3000_tap.h).
 */
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#include <errno.h>
#include <fcntl.h>
#include <unistd.h>
#include <pthread.h>
#include <sched.h>
#include <sys/ioctl.h>

#include <features/features_cpu.h>
#include <retro_miscellaneous.h>
#include <retro_timers.h>

#include "../audio_driver.h"
#include "../../verbosity.h"
#include "sf3000_music.h"
#include "sf3000_tap.h"

#define HC_AUDDEC_INIT      0x82780301U
#define HC_AUDDEC_START     0x20000304U
#define HC_SND_SET_VOLUME   0x8001080bU
#define HC_SND_GET_VOLUME   0x4001080cU
#define HC_SND_UNMUTE       0x2000080fU
#define HC_AUDDEC_CFG_SIZE  0x278
#define SF3000_FRAME_BYTES  4
#define SF3000_MIX_FRAMES   1024
#define SF3000_LOW_FRAMES   1200 /* 25 ms: with less than this left, the music goes on by itself */

struct hc_packet_header { uint32_t magic, pts_low, size, pts_high; };

/* Read by the screen driver for its speed report */
uint32_t sf3000_sound_wait_us = 0;

typedef struct sf3000_audio
{
   retro_time_t start_time;
   uint64_t frames_sent;
   unsigned rate;
   unsigned buffer_frames;
   int fd;
   bool nonblock;
   bool paused;
   sf_music_t *music;     /* NULL when there is none */
   int music_gain;
   sf_tap_t *tap;         /* a copy for the recorder, while there is one */
   int16_t mix[SF3000_MIX_FRAMES][2];
   pthread_t feeder;
   pthread_mutex_t lock;
   volatile bool feeding;
} sf3000_audio_t;

static void sf3000_audio_put32(uint8_t *cfg, unsigned offset, uint32_t value)
{
   memcpy(cfg + offset, &value, sizeof(value));
}

static bool sf3000_audio_write_all(int fd, const void *data, size_t len)
{
   const uint8_t *p = (const uint8_t*)data;
   unsigned tries   = 0;
   while (len)
   {
      ssize_t n = write(fd, p, len);
      if (n > 0)
      {
         p    += n;
         len  -= n;
         tries = 0;
      }
      else if (n < 0 && errno == EINTR)
         continue;
      else if ((n == 0 || errno == EAGAIN) && ++tries < 200)
         retro_sleep(5);
      else
         return false;
   }
   return true;
}

/* Frames sent but, by the clock, not yet heard */
static unsigned sf3000_audio_queued(sf3000_audio_t *aud)
{
   retro_time_t now = cpu_features_get_time_usec();
   uint64_t played;

   if (!aud->start_time)
      return 0;
   played = (uint64_t)(now - aud->start_time) * aud->rate / 1000000;
   if (played >= aud->frames_sent)
   {
      /* Ran dry: start counting afresh with the next packet */
      aud->start_time  = 0;
      aud->frames_sent = 0;
      return 0;
   }
   return (unsigned)(aud->frames_sent - played);
}

static bool sf3000_audio_send(sf3000_audio_t *aud, const void *s, unsigned frames)
{
   struct hc_packet_header hdr;
   hdr.magic    = 0xffffffff;
   hdr.pts_low  = 0;
   hdr.size     = frames * SF3000_FRAME_BYTES;
   hdr.pts_high = 0;
   if (     !sf3000_audio_write_all(aud->fd, &hdr, sizeof(hdr))
         || !sf3000_audio_write_all(aud->fd, s, hdr.size))
      return false;
   if (!aud->start_time)
      aud->start_time = cpu_features_get_time_usec();
   sf_tap_put(aud->tap, s, frames, aud->rate, aud->start_time + (int64_t)(aud->frames_sent * 1000000 / aud->rate));
   aud->frames_sent  += frames;
   return true;
}

static void *sf3000_audio_feeder(void *data)
{
   sf3000_audio_t *aud      = (sf3000_audio_t*)data;
   struct sched_param first = { .sched_priority = 20 };

   pthread_setschedparam(pthread_self(), SCHED_RR, &first);
   while (aud->feeding)
   {
      if (!aud->music_gain && (!aud->music->on || aud->music->hold || !aud->music->loud))
      {
         usleep(40000);
         continue;
      }
      pthread_mutex_lock(&aud->lock);
      while (sf3000_audio_queued(aud) < SF3000_LOW_FRAMES)
      {
         memset(aud->mix, 0, 480 * SF3000_FRAME_BYTES);
         if (     !sf_music_take(aud->music, aud->mix, 480, aud->music->loud, 1, &aud->music_gain)
               || !sf3000_audio_send(aud, aud->mix, 480))
            break;
      }
      pthread_mutex_unlock(&aud->lock);
      usleep(8000);
   }
   return NULL;
}

static void sf3000_audio_shut(sf3000_audio_t *aud)
{
   if (aud->feeding)
   {
      aud->feeding = false;
      pthread_join(aud->feeder, NULL);
   }
   if (aud->music)
      munmap(aud->music, sizeof(sf_music_t));
   if (aud->tap)
      munmap(aud->tap, sizeof(sf_tap_t));
   if (aud->fd >= 0)
      close(aud->fd);
   aud->music       = NULL;
   aud->tap         = NULL;
   aud->fd          = -1;
   aud->start_time  = 0;
   aud->frames_sent = 0;
   aud->music_gain  = 0;
}

static bool sf3000_audio_open(sf3000_audio_t *aud)
{
   uint8_t cfg[HC_AUDDEC_CFG_SIZE];
   int snd_fd;

   if ((aud->fd = open("/dev/auddec", O_RDWR)) < 0)
   {
      RARCH_ERR("[SF3000] Cannot open /dev/auddec.\n");
      return false;
   }

   memset(cfg, 0, sizeof(cfg));
   cfg[0x02] = 16;                                /* bits per sample */
   cfg[0x03] = 2;                                 /* channels        */
   sf3000_audio_put32(cfg, 0x004, 0x00010000);    /* raw PCM         */
   sf3000_audio_put32(cfg, 0x00c, aud->rate);
   sf3000_audio_put32(cfg, 0x018, 1);
   sf3000_audio_put32(cfg, 0x01c, 100);
   sf3000_audio_put32(cfg, 0x244, 100);
   if (ioctl(aud->fd, HC_AUDDEC_INIT, cfg) != 0)
   {
      RARCH_ERR("[SF3000] Sound device rejected %u Hz stereo.\n", aud->rate);
      return false;
   }
   ioctl(aud->fd, HC_AUDDEC_START, 0);

   /* Leave the volume where the user's volume keys put it */
   if ((snd_fd = open("/dev/sndC0i2so", O_WRONLY)) >= 0)
   {
      uint8_t volume = 0;
      if (ioctl(snd_fd, HC_SND_GET_VOLUME, &volume) == 0 && volume <= 100)
         ioctl(snd_fd, HC_SND_SET_VOLUME, &volume);
      ioctl(snd_fd, HC_SND_UNMUTE, 0);
      close(snd_fd);
   }

   aud->tap = sf_tap_map();
   if (aud->rate == 48000 && (aud->music = sf_music_map(1)))
   {
      if (!sf_music_alive(aud->music))
      {
         munmap(aud->music, sizeof(sf_music_t));
         aud->music = NULL;
      }
      else
      {
         aud->feeding = true;
         if (pthread_create(&aud->feeder, NULL, sf3000_audio_feeder, aud))
            aud->feeding = false;
      }
   }

   RARCH_LOG("[SF3000] Sound at %u Hz, %u frames buffered%s.\n",
         aud->rate, aud->buffer_frames, aud->music ? ", with music" : "");
   return true;
}

static sf3000_audio_t *sf3000_audio_live;

/* While a game is set aside, the console's menu has the sound device (sf3000_joypad.c) */
void sf3000_audio_rest(void)
{
   if (sf3000_audio_live)
      sf3000_audio_shut(sf3000_audio_live);
}

void sf3000_audio_wake(void)
{
   if (sf3000_audio_live && !sf3000_audio_open(sf3000_audio_live))
      sf3000_audio_shut(sf3000_audio_live); /* the game goes on without sound */
}

static void sf3000_audio_free(void *data)
{
   sf3000_audio_t *aud = (sf3000_audio_t*)data;
   if (!aud)
      return;
   if (sf3000_audio_live == aud)
      sf3000_audio_live = NULL;
   sf3000_audio_shut(aud);
   free(aud);
}

static void *sf3000_audio_init(const char *device, unsigned rate,
      unsigned latency, unsigned block_frames, unsigned *new_rate)
{
   sf3000_audio_t *aud = (sf3000_audio_t*)calloc(1, sizeof(*aud));

   if (!aud)
      return NULL;

   aud->fd            = -1;
   aud->rate          = rate ? rate : 48000;
   aud->buffer_frames = (aud->rate * MAX(latency, 32)) / 1000;
   pthread_mutex_init(&aud->lock, NULL);
   if (!sf3000_audio_open(aud))
   {
      sf3000_audio_free(aud);
      return NULL;
   }
   sf3000_audio_live = aud;
   return aud;
}

static ssize_t sf3000_audio_write(void *data, const void *s, size_t len)
{
   sf3000_audio_t *aud = (sf3000_audio_t*)data;
   const uint8_t *src  = (const uint8_t*)s;
   size_t written      = 0;

   len -= len % SF3000_FRAME_BYTES;
   if (aud->fd < 0) /* no sound device: keep the game's pace all the same */
   {
      if (!aud->nonblock)
         retro_sleep((unsigned)(len / SF3000_FRAME_BYTES * 1000 / aud->rate));
      return len;
   }

   while (written < len)
   {
      bool ok;
      unsigned queued, space, frames;

      if (aud->music)
         pthread_mutex_lock(&aud->lock);
      queued = sf3000_audio_queued(aud);
      space  = (queued < aud->buffer_frames)
            ? aud->buffer_frames - queued : 0;
      frames = MIN(space, (len - written) / SF3000_FRAME_BYTES);

      /* Wait for room rather than sending tiny packets */
      if (!frames || (frames < 64 && frames * SF3000_FRAME_BYTES < len - written))
      {
         if (aud->music)
            pthread_mutex_unlock(&aud->lock);
         if (aud->nonblock)
            break;
         {
            retro_time_t before = cpu_features_get_time_usec();
            retro_sleep(1);
            sf3000_sound_wait_us += (uint32_t)(cpu_features_get_time_usec() - before);
         }
         continue;
      }

      if (aud->music)
      {
         frames = MIN(frames, SF3000_MIX_FRAMES);
         memcpy(aud->mix, src + written, frames * SF3000_FRAME_BYTES);
         sf_music_take(aud->music, aud->mix, frames, aud->music->loud, 1, &aud->music_gain);
         ok = sf3000_audio_send(aud, aud->mix, frames);
         pthread_mutex_unlock(&aud->lock);
      }
      else
         ok = sf3000_audio_send(aud, src + written, frames);
      if (!ok)
         return -1;
      written += frames * SF3000_FRAME_BYTES;
   }
   return written;
}

static bool sf3000_audio_stop(void *data)
{
   ((sf3000_audio_t*)data)->paused = true;
   return true;
}

static bool sf3000_audio_start(void *data, bool is_shutdown)
{
   ((sf3000_audio_t*)data)->paused = false;
   return true;
}

static bool sf3000_audio_alive(void *data)
{
   sf3000_audio_t *aud = (sf3000_audio_t*)data;
   return aud && !aud->paused;
}

static void sf3000_audio_set_nonblock_state(void *data, bool state)
{
   ((sf3000_audio_t*)data)->nonblock = state;
}

static bool sf3000_audio_use_float(void *data) { return false; }

static size_t sf3000_audio_write_avail(void *data)
{
   sf3000_audio_t *aud = (sf3000_audio_t*)data;
   unsigned queued     = sf3000_audio_queued(aud);
   return (queued < aud->buffer_frames)
         ? (aud->buffer_frames - queued) * SF3000_FRAME_BYTES : 0;
}

static size_t sf3000_audio_buffer_size(void *data)
{
   return ((sf3000_audio_t*)data)->buffer_frames * SF3000_FRAME_BYTES;
}

audio_driver_t audio_sf3000 = {
   sf3000_audio_init,
   sf3000_audio_write,
   sf3000_audio_stop,
   sf3000_audio_start,
   sf3000_audio_alive,
   sf3000_audio_set_nonblock_state,
   sf3000_audio_free,
   sf3000_audio_use_float,
   "sf3000",
   NULL, /* device_list_new */
   NULL, /* device_list_free */
   sf3000_audio_write_avail,
   sf3000_audio_buffer_size,
};
