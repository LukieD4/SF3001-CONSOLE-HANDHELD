/*  RetroArch - A frontend for libretro.
 *  SF3000 built-in buttons.
 *  Licensed under the GNU GPL, version 3 or later.
 *
 *  The stock 'cubevol' service reads the buttons and publishes them as one
 *  32-bit word in System V shared memory, keyed by ftok("/tmp/joy_key", 'a').
 */
#include <errno.h>
#include <fcntl.h>
#include <signal.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <unistd.h>
#include <sys/ipc.h>
#include <sys/shm.h>

#include <libretro.h>
#include <retro_miscellaneous.h>
#include <features/features_cpu.h>
#include <string/stdstring.h>

#include "../input_driver.h"
#include "../../command.h"
#include "../../configuration.h"
#include "../../core_option_manager.h"
#include "../../frontend/frontend_driver.h"
#include "../../paths.h"
#include "../../runloop.h"
#include "../../tasks/tasks_internal.h"
#include "../../verbosity.h"

#define SF3000_PAD_NAME "SF3000 Buttons"
#define SF3000_KEY_FILE "/tmp/joy_key"
#define SF3000_FN_BIT   16 /* seen on the related R36SX; unconfirmed on SF3000 */

extern uint64_t lifecycle_state;

void sf3000_audio_rest(void); /* sf3000_audio.c */
void sf3000_audio_wake(void);
void sf3000_video_rest(void); /* sf3000_gfx.c */
bool sf3000_video_wake(void);
bool sf3000_turned(void);
void sf3000_park_check(void);

/* Index = bit in the shared word. The word names the face buttons by their labels,
 * and the console has Y at the top, X left, B right and A at the bottom. RetroArch
 * and the games go by position (X top, Y left, A right, B bottom), so translate. */
static const uint8_t sf3000_bit_to_retro[16] = {
   RETRO_DEVICE_ID_JOYPAD_SELECT, RETRO_DEVICE_ID_JOYPAD_L3,
   RETRO_DEVICE_ID_JOYPAD_R3,     RETRO_DEVICE_ID_JOYPAD_START,
   RETRO_DEVICE_ID_JOYPAD_UP,     RETRO_DEVICE_ID_JOYPAD_RIGHT,
   RETRO_DEVICE_ID_JOYPAD_DOWN,   RETRO_DEVICE_ID_JOYPAD_LEFT,
   RETRO_DEVICE_ID_JOYPAD_L2,     RETRO_DEVICE_ID_JOYPAD_R2,
   RETRO_DEVICE_ID_JOYPAD_L,      RETRO_DEVICE_ID_JOYPAD_R,
   RETRO_DEVICE_ID_JOYPAD_Y, /* X, left  */  RETRO_DEVICE_ID_JOYPAD_B, /* A, bottom */
   RETRO_DEVICE_ID_JOYPAD_A, /* B, right */  RETRO_DEVICE_ID_JOYPAD_X  /* Y, top    */
};

static volatile uint32_t *pad_word = NULL;
static uint16_t pad_state          = 0;
static bool pad_turned             = false; /* the console is held the other way up: so is the D-pad */
static bool pad_fn_was_down        = false;
static bool pad_hush_start         = false;
static unsigned pad_retry          = 0;

/* Start + Select. A tap opens or closes RetroArch's menu when it is let go,
 * holding it sets the game aside (or ends it) and brings our own menu back. */
#define SF3000_BOTH    ((1u << 3) | 1u)
#define SF3000_HOLD_MS 1000
#define SF3000_KEY_MS  100 /* how long RetroArch gets to see the order */
static uint32_t pad_both_since     = 0; /* 0 = not pressed */
static bool pad_both_done          = false;
static bool pad_hush_both          = false;
static uint32_t pad_order_at       = 0;
static int pad_order               = -1;
static bool pad_hush_all           = false; /* back from the menu: what is still held is not for the game */
static bool pad_park               = false; /* the game is to be set aside */

#ifndef SF3000_CLOCK
static uint32_t sf3000_clock(void)
{
   struct timespec t;
   clock_gettime(CLOCK_MONOTONIC, &t);
   return (uint32_t)t.tv_sec * 1000 + t.tv_nsec / 1000000;
}
#endif

static void sf3000_order(int key, uint32_t now)
{
   pad_order    = key;
   pad_order_at = now;
   BIT64_SET(lifecycle_state, key);
}

static bool sf3000_joypad_attach(void)
{
   void *mem;
   int id;
   key_t key = ftok(SF3000_KEY_FILE, 'a');

   if (key == (key_t)-1)
      return false;
   if ((id = shmget(key, sizeof(uint32_t), 0666)) < 0)
      return false;
   if ((mem = shmat(id, NULL, SHM_RDONLY)) == (void*)-1)
      return false;

   pad_word = (volatile uint32_t*)mem;
   RARCH_LOG("[SF3000] Buttons connected.\n");
   return true;
}

static void *sf3000_joypad_init(void *data)
{
   pad_state       = 0;
   pad_retry       = 0;
   pad_fn_was_down = false;
   pad_both_since  = 0;
   pad_hush_both   = true; /* still held from before: not for the game */
   pad_order       = -1;
   pad_turned      = sf3000_turned();
   BIT64_CLEAR(lifecycle_state, RARCH_QUIT_KEY);
   BIT64_CLEAR(lifecycle_state, RARCH_MENU_TOGGLE);

   /* cubevol may start after us, so keep trying from poll() */
   if (!pad_word && !sf3000_joypad_attach())
      RARCH_WARN("[SF3000] Button service not ready yet, will keep trying.\n");

   input_autoconfigure_connect(SF3000_PAD_NAME, NULL, NULL,
         sf3000_joypad.ident, 0, 0, 0);
   return (void*)-1;
}

static bool sf3000_joypad_query_pad(unsigned port) { return port == 0; }

static void sf3000_joypad_destroy(void)
{
   if (pad_word)
      shmdt((const void*)pad_word);
   pad_word  = NULL;
   pad_state = 0;
   BIT64_CLEAR(lifecycle_state, RARCH_MENU_TOGGLE);
   BIT64_CLEAR(lifecycle_state, RARCH_QUIT_KEY);
}

static int32_t sf3000_joypad_button(unsigned port, uint16_t joykey)
{
   if (port != 0 || joykey >= 16)
      return 0;
   return pad_state & (1 << joykey);
}

static void sf3000_joypad_get_buttons(unsigned port, input_bits_t *state)
{
   if (port == 0)
   {
      BITS_COPY16_PTR(state, pad_state);
   }
   else
   {
      BIT256_CLEAR_ALL_PTR(state);
   }
}

static int16_t sf3000_joypad_axis(unsigned port, uint32_t joyaxis) { return 0; }

static int16_t sf3000_joypad_state(rarch_joypad_info_t *joypad_info,
      const struct retro_keybind *binds, unsigned port)
{
   int i;
   int16_t ret = 0;

   if (joypad_info->joy_idx != 0)
      return 0;

   for (i = 0; i < RARCH_FIRST_CUSTOM_BIND; i++)
   {
      const uint16_t joykey = (binds[i].joykey != NO_BTN)
         ? binds[i].joykey : joypad_info->auto_binds[i].joykey;
      if (joykey != NO_BTN && joykey < 16 && (pad_state & (1 << joykey)))
         ret |= (1 << i);
   }
   return ret;
}

static void sf3000_joypad_poll(void)
{
   uint32_t raw, now;
   uint16_t state = 0;
   bool fn;
   int i;

   if (!pad_word)
   {
      /* Try again about twice a second */
      if (++pad_retry % 30 != 0 || !sf3000_joypad_attach())
         return;
   }

   raw = *pad_word;
   if (pad_turned)
      raw = (raw & ~0xf0u) | (raw >> 2 & 0x30) | (raw << 2 & 0xc0);
   if (pad_hush_all)
   {
      if (raw & 0xffff)
         raw &= ~0xffffu;
      else
         pad_hush_all = false;
   }
   /* R2 + Start takes a screenshot (osd.so does that): keep that Start from the game, as it often means pause */
   if (!(raw & (1u << 3)))
      pad_hush_start = false;
   else if (raw & (1u << 9))
      pad_hush_start = true;
   if (pad_hush_start)
      raw &= ~(1u << 3);
   now             = sf3000_clock() | 1;
   if ((raw & SF3000_BOTH) == SF3000_BOTH && !pad_hush_both)
   {
      pad_both_since = now;
      pad_both_done  = false;
      pad_hush_both  = true;
   }
   else if (pad_both_since && !pad_both_done)
   {
      if ((raw & SF3000_BOTH) != SF3000_BOTH)
      {
         sf3000_order(RARCH_MENU_TOGGLE, now);
         pad_both_done = true;
      }
      else if (now - pad_both_since >= SF3000_HOLD_MS)
      {
         RARCH_LOG("[SF3000] Start + Select held: back to the console's menu.\n");
         if (getenv("SF3000_PARK"))
            pad_park = true;
         else
            sf3000_order(RARCH_QUIT_KEY, now);
         pad_both_done = true;
      }
   }
   if (!(raw & SF3000_BOTH))
   {
      pad_hush_both  = false;
      pad_both_since = 0;
   }
   if (pad_hush_both)
      raw &= ~SF3000_BOTH; /* the game sees neither until both are up */
   for (i = 0; i < 16; i++)
      if (raw & (1u << i))
         state |= (1 << sf3000_bit_to_retro[i]);
   pad_state = state;

   /* The menu key acts once per press */
   fn = (raw & (1u << SF3000_FN_BIT)) != 0;
   if (fn && !pad_fn_was_down)
      sf3000_order(RARCH_MENU_TOGGLE, now);
   else if (pad_order >= 0 && now - pad_order_at >= SF3000_KEY_MS)
   {
      BIT64_CLEAR(lifecycle_state, pad_order);
      pad_order = -1;
   }
   pad_fn_was_down = fn;
}

/* A game set aside: everything is saved, the screen and the sound device are given back,
 * and this program sleeps until start.sh writes "go" or "quit" into the pipe.
 * Called by RetroArch's main loop between two pictures (apply.py).
 * SF3000_PARK holds the process number of start.sh; without it, holding the buttons ends the game. */
#define SF3000_PIPE   "/tmp/park"
#define SF3000_PARKED "/tmp/park.ok"

static void sf3000_first_to_go(const char *score) /* if memory runs out: this one, not the menu */
{
   int fd = open("/proc/self/oom_score_adj", O_WRONLY);
   if (fd < 0)
      return;
   if (write(fd, score, strlen(score)) < 0) { }
   close(fd);
}

/* The emulator's options go to the card now, because the console's menu may change them while the game sleeps */
static void sf3000_options_save(runloop_state_t *running)
{
   config_file_t *conf;
   const char *path = path_get(RARCH_PATH_CORE_OPTIONS);
   if (!running->core_options)
      return;
   if (string_is_empty(path))
      path = running->core_options->conf_path;
   if (string_is_empty(path) || !(conf = config_file_new_from_path_to_string(path)))
      return;
   core_option_manager_flush(running->core_options, conf);
   config_file_write(conf, path, true); /* does nothing if nothing changed */
   config_file_free(conf);
}

void sf3000_park_check(void)
{
   char word[8]             = "";
   int fd                   = -1;
   uint32_t from            = sf3000_clock();
   runloop_state_t *running = runloop_state_get_ptr();
   const char *shell        = getenv("SF3000_PARK");

   if (!pad_park)
      return;
   pad_park = false;
   if (!shell || atoi(shell) < 2 || access(SF3000_PIPE, F_OK)
         || !(running->flags & RUNLOOP_FLAG_CORE_RUNNING))
   {
      sf3000_order(RARCH_QUIT_KEY, sf3000_clock() | 1);
      return;
   }

   command_event(CMD_EVENT_SAVE_FILES, NULL);
   sf3000_options_save(running);
   if (config_get_ptr()->bools.savestate_auto_save) /* "Resume games" */
      command_event_save_auto_state();
   sf3000_audio_rest();
   sf3000_video_rest();
   sf3000_first_to_go("900");
   RARCH_LOG("[SF3000] Game set aside, saved in %u ms.\n", (unsigned)(sf3000_clock() - from));
   from = sf3000_clock();
   if ((fd = open(SF3000_PARKED, O_WRONLY | O_CREAT, 0644)) >= 0)
      close(fd);
   if (fd >= 0 && kill(atoi(shell), SIGUSR1) == 0)
   {
      while ((fd = open(SF3000_PIPE, O_RDONLY)) < 0 && errno == EINTR
            && frontend_driver_get_signal_handler_state() != 1) { }
      if (fd >= 0)
      {
         if (read(fd, word, sizeof(word) - 1) < 0)
            word[0] = 0;
         close(fd);
      }
   }
   sf3000_first_to_go("0");

   pad_state      = 0;
   pad_both_since = 0;
   pad_hush_all   = true;
   if (strncmp(word, "go", 2) || !sf3000_video_wake())
   {
      RARCH_LOG("[SF3000] Game ends after %u s aside.\n", (unsigned)(sf3000_clock() - from) / 1000);
      path_set(RARCH_PATH_CORE_OPTIONS, "/tmp/park.opt"); /* its old options must not replace newer ones on the card */
      sf3000_order(RARCH_QUIT_KEY, sf3000_clock() | 1);
      return;
   }
   pad_turned = sf3000_turned();
   sf3000_audio_wake();
   running->frame_time_last       = 0; /* the time away does not count */
   running->core_runtime_last     = cpu_features_get_time_usec();
   running->frame_limit_last_time = running->core_runtime_last;
   RARCH_LOG("[SF3000] Game goes on after %u s aside.\n", (unsigned)(sf3000_clock() - from) / 1000);
}

static const char *sf3000_joypad_name(unsigned port)
{
   return (port == 0) ? SF3000_PAD_NAME : NULL;
}

input_device_driver_t sf3000_joypad = {
   sf3000_joypad_init,
   sf3000_joypad_query_pad,
   sf3000_joypad_destroy,
   sf3000_joypad_button,
   sf3000_joypad_state,
   sf3000_joypad_get_buttons,
   sf3000_joypad_axis,
   sf3000_joypad_poll,
   NULL, /* set_rumble */
   NULL, /* set_rumble_gain */
   NULL, /* set_sensor_state */
   NULL, /* get_sensor_input */
   sf3000_joypad_name,
   "sf3000",
};
