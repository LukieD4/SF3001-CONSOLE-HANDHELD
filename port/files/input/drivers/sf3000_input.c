/*  RetroArch - A frontend for libretro.
 *  SF3000 input driver. Everything happens in the joypad driver.
 *  Licensed under the GNU GPL, version 3 or later.
 */
#include <stdint.h>
#include <stdlib.h>
#include <libretro.h>
#include "../input_driver.h"

static void *sf3000_input_init(const char *joypad_driver) { return (void*)-1; }
static void sf3000_input_free(void *data) { }
static uint64_t sf3000_input_get_capabilities(void *data)
{
   return (1 << RETRO_DEVICE_JOYPAD);
}

input_driver_t input_sf3000 = {
   sf3000_input_init,
   NULL,                         /* poll */
   NULL,                         /* input_state */
   sf3000_input_free,
   NULL,                         /* set_sensor_state */
   NULL,                         /* get_sensor_input */
   sf3000_input_get_capabilities,
   "sf3000",
   NULL,                         /* grab_mouse */
   NULL,                         /* grab_stdin */
   NULL                          /* keypress_vibrate */
};
