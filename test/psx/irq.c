/* irq.c : PlayStation test program that works like real games do: a timer handler hung into the BIOS's list (long, as a sound driver's), a second handler for the picture interrupt, memory from the BIOS's heap.
 * Bars: pictures (white), timer ticks (yellow), heap (green, red when it gave nothing). */
typedef unsigned char u8; typedef unsigned short u16; typedef unsigned int u32;
#define R32(a) (*(volatile u32 *)(a))
#define GP0 R32(0x1F801810)
#define GP1 R32(0x1F801814)
#define XY(x, y) ((((u32)(y) & 0xFFFF) << 16) | ((u32)(x) & 0xFFFF))
void main(void);
__asm__(".section .start\n.globl _start\n_start: lui $sp,0x801f\n ori $sp,0xfff0\n la $gp,_gp\n j main\n nop\n"
   ".globl bios_a\nbios_a: move $t1,$a3\n li $t2,0xa0\n jr $t2\n nop\n.globl bios_b\nbios_b: move $t1,$a3\n li $t2,0xb0\n jr $t2\n nop\n.globl bios_c\nbios_c: move $t1,$a3\n li $t2,0xc0\n jr $t2\n nop\n.text\n");
u32 bios_a(u32, u32, u32, u32), bios_b(u32, u32, u32, u32), bios_c(u32, u32, u32, u32); extern char _gp[];
static volatile u32 ticks, vbl, noise = 1; static u32 queue[4], jump[12], irq_stack[1024]; static u32 heap[4096];
static int timer(void)      /* called by the BIOS for every interrupt */
{
   int i; if (R32(0x1F801070) & 1) return 0;      /* the BIOS has cleared the timer's own mark already: what is not the picture is the timer */
   for (i = 0; i < 9000; i++) noise = noise * 1103515245u + 12345u;
   ticks++; return 0;
}
static void picture(void) { if (R32(0x1F801070) & 1) { R32(0x1F801070) = ~1u; vbl++; } bios_b(0, 0, 0, 0x17); for (;;) ; }      /* ReturnFromException */
static void gpu_wait(void) { while (!(GP1 & (1u << 28))) ; }
static void rect(u32 c, int x, int y, int w, int h) { gpu_wait(); GP0 = 0x60000000 | c; GP0 = XY(x, y); GP0 = XY(w, h); }
void main(void)
{
   u32 f = 0, seen; int buf = 0;
   R32(0x1F801074) = 0; R32(0x1F801070) = 0; bios_a((u32)heap, sizeof(heap), 0, 0x39);
   queue[1] = (u32)timer; bios_c(2, (u32)queue, 0, 0x02); jump[0] = (u32)picture; jump[1] = (u32)(irq_stack + 1000); jump[11] = (u32)_gp; bios_b((u32)jump, 0, 0, 0x19);
   GP1 = 0; GP1 = 0x08000001; GP1 = 0x06000000 | 0x260 | (0x260 + 320 * 8) << 12; GP1 = 0x07000000 | 0x10 | 0x100 << 10; GP1 = 0x03000000;
   R32(0x1F801124) = 0; R32(0x1F801128) = 25000; R32(0x1F801124) = 0x258; R32(0x1F801074) = 0x41; __asm__ volatile("mfc0 $t0,$12\n nop\n ori $t0,0x401\n mtc0 $t0,$12\n nop\n nop" ::: "t0");
   for (;;)
   {
      int oy = buf ? 240 : 0; u32 *p = (u32 *)bios_a(64 + f % 7 * 16, 0, 0, 0x33), ok = p != 0; if (ok) { *p = f; bios_a((u32)p, 0, 0, 0x34); }
      gpu_wait(); GP0 = 0xE3000000 | oy << 10; GP0 = 0xE4000000 | (oy + 239) << 10 | 319; GP0 = 0xE5000000 | oy << 11; GP0 = 0x02402010; GP0 = XY(0, oy); GP0 = XY(320, 240);
      rect(ok ? 0x00FF00 : 0x0000FF, 8, 8, 24, 24); rect(0xFFFFFF, 0, 60, f % 320, 20); rect(0x00FFFF, 0, 100, ticks % 320, 20); rect(noise & 0xFFFFFF, 100, 160, 100, 40);
      seen = vbl; while (vbl == seen) ; GP1 = 0x05000000 | oy << 10; buf ^= 1; f++;
   }
}
