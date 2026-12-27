/*  SF3000: lets the recorder hear what is being played.
 *  Licensed under the GNU GPL, version 3 or later.
 *
 *  Only one program at a time has the sound device. While a recording is being made ('on'), that program also
 *  leaves a copy of everything it sends here, with the time at which it will be heard.
 */
#ifndef SF3000_TAP_H
#define SF3000_TAP_H
#include <fcntl.h>
#include <stdint.h>
#include <string.h>
#include <sys/mman.h>
#include <sys/stat.h>
#include <unistd.h>
#define SF_TAP_FILE  "/tmp/sound_tap.shm"
#define SF_TAP_RING  (128 << 10)     /* samples, 2.7 seconds */
#define SF_TAP_MARKS 2048
typedef struct
{
   volatile int32_t on;              /* a recording is being made */
   volatile uint32_t in, marks;      /* samples and pieces so far */
   struct { uint32_t at, n, rate, pad; int64_t heard; } mark[SF_TAP_MARKS];      /* heard: microseconds of the console's running clock */
   int16_t s[SF_TAP_RING][2];
} sf_tap_t;
/* takes no real memory until something is recorded */
static __attribute__((unused)) sf_tap_t *sf_tap_map(void)
{
   void *p = MAP_FAILED; struct stat st; int d = open(SF_TAP_FILE, O_RDWR | O_CREAT | O_CLOEXEC, 0666);
   if (d < 0) return NULL;
   if (!fstat(d, &st) && (st.st_size >= (off_t)sizeof(sf_tap_t) || !ftruncate(d, sizeof(sf_tap_t)))) p = mmap(NULL, sizeof(sf_tap_t), PROT_READ | PROT_WRITE, MAP_SHARED, d, 0);
   close(d); return p == MAP_FAILED ? NULL : (sf_tap_t *)p;
}
static __attribute__((unused)) void sf_tap_put(sf_tap_t *t, const void *sound, uint32_t n, uint32_t rate, int64_t heard)
{
   uint32_t at, k, m; if (!t || !t->on || !n || n > SF_TAP_RING / 2) return;
   at = t->in; k = SF_TAP_RING - (at & (SF_TAP_RING - 1)); if (k > n) k = n;
   memcpy(t->s[at & (SF_TAP_RING - 1)], sound, k * 4); if (k < n) memcpy(t->s[0], (const char *)sound + k * 4, (n - k) * 4);
   m = t->marks; t->mark[m % SF_TAP_MARKS].at = at; t->mark[m % SF_TAP_MARKS].n = n; t->mark[m % SF_TAP_MARKS].rate = rate; t->mark[m % SF_TAP_MARKS].heard = heard;
   t->in = at + n; __sync_synchronize(); t->marks = m + 1;
}
#endif
