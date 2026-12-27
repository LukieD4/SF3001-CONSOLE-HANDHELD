/*  RetroArch - A frontend for libretro.
 *
 *  Recording on the SF3000. The console has one recorder for everything (port/record): a program of its own that
 *  reads the screen and hears the sound. "Start Recording" in RetroArch only asks the service that runs it, osd.so,
 *  to start and stop. That service also shows the messages. Holding R2 + Start does the same, anywhere.
 *
 *  RetroArch is free software: you can redistribute it and/or modify it under the terms of the GNU General
 *  Public License as published by the Free Software Foundation, either version 3 of the License, or (at your
 *  option) any later version. RetroArch is distributed WITHOUT ANY WARRANTY. See the GNU GPL for details.
 */
#include <fcntl.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

#include "../record_driver.h"
#include "../../verbosity.h"

typedef struct { bool on; } sf_record_t;

static bool sf_order(const char *what)
{
   bool ok;
   int fd = open("/tmp/osd", O_WRONLY | O_NONBLOCK);
   if (fd < 0)
      return false;                            /* the service is not running */
   ok = write(fd, what, strlen(what)) == (ssize_t)strlen(what);
   close(fd);
   return ok;
}

static bool sf_record_finalize(void *data)
{
   sf_record_t *r = (sf_record_t*)data;
   if (!r || !r->on)
      return false;
   r->on = false;
   return sf_order("rec off\n");
}

static void sf_record_free(void *data)
{
   sf_record_finalize(data);
   free(data);
}

static void *sf_record_new(const struct record_params *params)
{
   sf_record_t *r = (sf_record_t*)calloc(1, sizeof(*r));
   (void)params;
   if (!r)
      return NULL;
   if (!(r->on = sf_order("rec on\n")))
   {
      RARCH_ERR("[SF3000] The recorder does not answer.\n");
      free(r);
      return NULL;
   }
   return r;
}

static bool sf_record_push_video(void *data, const struct record_video_data *v) { return true; }
static bool sf_record_push_audio(void *data, const struct record_audio_data *a) { return true; }

const record_driver_t record_sf3000 = {
   sf_record_new,
   sf_record_free,
   sf_record_push_video,
   sf_record_push_audio,
   sf_record_finalize,
   "sf3000",
};
