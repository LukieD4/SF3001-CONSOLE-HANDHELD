/* see.h : what osd.so tells the recorder about the layer above the picture (/dev/fb1): where something stands on it. In /tmp/osd.see, only kept up while a recording runs.
 * Places are those of the upright picture, 854 x 480. turned: the console is held the other way up (Settings > Video Settings > Orientation), so both layers are upside down in the memory */
#pragma once
#include <stdint.h>
#define SF_SEE_FILE "/tmp/osd.see"
#define SF_SEE_MARK 0x53454532u
#define SF_TURNED "/tmp/turn"      /* "1" when turned; the menu writes it */
typedef struct { uint32_t mark; volatile uint32_t turn; volatile int turned, dot /* 1: one of the places is the red dot of the recording, which is always there */, n; struct { int16_t x, y, w, h; } at[8]; } sf_see_t;      /* turn goes up whenever a place changes */
