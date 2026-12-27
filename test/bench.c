/* speed of the new and old picture drawing and of decoding, next to the menu's background, whose real speed on the console is known */
#define main media_main
#include "media.c"
#undef main
static double ms(void) { struct timespec t; clock_gettime(CLOCK_MONOTONIC, &t); return t.tv_sec * 1e3 + t.tv_nsec / 1e6; }
int main(int argc, char **argv)
{
   int i, n; double a, base_; pic_t p; side_t s; static int16_t b[4096][2]; static dec_t d; static conv_t c; sf_music_t *m = calloc(1, sizeof(*m)); fb.px = malloc(W * H * 2); tables(); set_light(1);
   a = ms(); for (i = 0; i < 40; i++) backdrop(i * 30, 1, .55f); base_ = (ms() - a) / 40; printf("background %.2f ms = 1\n", base_);
   p.w = 1500; p.h = 968; p.px = malloc(1500 * 968 * 3); for (i = 0; i < 1500 * 968 * 3; i++) p.px[i] = i * 7 ^ i >> 9;
   a = ms(); side_from(&s, &p, 1500, 968); printf("turning %.2f\n", (ms() - a) / base_);
   a = ms(); for (i = 0; i < 10; i++) pic_draw(&p, 100 + i, 100, 744 / 1.f, 418, 0, 0, W, H, 1); printf("old zoom %.2f\n", (ms() - a) / 10 / base_);
   a = ms(); for (i = 0; i < 40; i++) side_draw(&s, 100 + i, 100, 744.f / W, 0, 0, W, H, 0); printf("new zoom %.2f\n", (ms() - a) / 40 / base_);
   a = ms(); for (i = 0; i < 40; i++) side_draw(&s, 100 + i, 100, 744.f / W, 0, 0, W, H, 1); printf("new zoom, moving %.2f\n", (ms() - a) / 40 / base_);
   a = ms(); for (i = 0; i < 40; i++) side_draw(&s, 100 + i, 100, 1, 0, 0, W, H, 0); printf("new still %.2f\n", (ms() - a) / 40 / base_);
   into = m; for (n = 1; n < argc; n++) { double t; if (!dec_open(&d, argv[n])) { printf("cannot open %s\n", argv[n]); continue; } conv_open(&c, d.rate); a = ms(); while (d.at < 20 && (i = dec_read(&d, b, 4096))) conv_put(&c, (const int16_t (*)[2])b, i); t = ms() - a; printf("%s: %.1f s of music took %.0f ms = %.1f backgrounds a second\n", base_name(argv[n]), d.at, t, t / d.at / base_); dec_close(&d); }
   return 0;
}
