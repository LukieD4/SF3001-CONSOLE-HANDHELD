/* the screen of fakehw.c / see.c for the recorder: /tmp/fb.raw is the memory, /tmp/fb.var the mode */
#include <fcntl.h>
#include <string.h>
#include <sys/ioctl.h>
#include <linux/fb.h>
#include <unistd.h>
static int f_one = -1;      /* the layer of the messages: /tmp/fb1.raw, written by see.c */
static int f_open(const char *p, int fl, int m) { if (!strcmp(p, "/dev/fb1")) return f_one = open("/tmp/fb1.raw", fl, m); return open(strcmp(p, "/dev/fb0") ? p : "/tmp/fb.raw", fl, m); }
static int f_ioctl(int f, unsigned long r, void *d) { if (f >= 0 && f == f_one) { if (r == FBIOGET_FSCREENINFO) { memset(d, 0, sizeof(struct fb_fix_screeninfo)); ((struct fb_fix_screeninfo *)d)->smem_len = 480 * 854 * 4; } else { struct fb_var_screeninfo *v = d; memset(v, 0, sizeof(*v)); v->xres = v->xres_virtual = 480; v->yres = v->yres_virtual = 854; v->bits_per_pixel = 32; } return 0; } if (r == FBIOGET_FSCREENINFO) { memset(d, 0, sizeof(struct fb_fix_screeninfo)); ((struct fb_fix_screeninfo *)d)->smem_len = 0xe11000; return 0; } if (r == FBIOGET_VSCREENINFO) { int v = open("/tmp/fb.var", O_RDONLY), k = v < 0 ? -1 : (int)pread(v, d, sizeof(struct fb_var_screeninfo), 0); if (v >= 0) close(v); return k > 100 ? 0 : -1; } return -1; }
#define F_PICK(a, b, c, n, ...) n
#define F3(p, f, m) f_open(p, f, m)
#define F2(p, f) f_open(p, f, 0)
#define open(...) F_PICK(__VA_ARGS__, F3, F2, 0)(__VA_ARGS__)
#define ioctl(f, r, d) f_ioctl(f, r, d)
