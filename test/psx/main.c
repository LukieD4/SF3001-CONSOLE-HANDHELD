/* Original PlayStation test program: spinning cube using the 3D chip (GTE), pad, sound chip, CPU self-check. */
typedef unsigned char u8; typedef unsigned short u16; typedef unsigned int u32; typedef short s16; typedef int s32;
#define R32(a) (*(volatile u32*)(a))
#define R16(a) (*(volatile u16*)(a))
#define R8(a)  (*(volatile u8*)(a))
#define GP0 R32(0x1F801810)
#define GP1 R32(0x1F801814)
#define XY(x,y) ((((u32)(y) & 0xFFFF) << 16) | ((u32)(x) & 0xFFFF))
void main(void);
__asm__(".section .start\n.globl _start\n_start: lui $sp,0x801f\n ori $sp,0xfff0\n la $gp,_gp\n j main\n nop\n.text\n");
static void gpu_wait(void) { while (!(GP1 & (1u << 28))) ; }
static void rect(u32 c, int x, int y, int w, int h) { gpu_wait(); GP0 = 0x60000000 | c; GP0 = XY(x, y); GP0 = XY(w, h); }
/* sine table by recurrence, 4096 = 1.0, 256 steps */
static s16 sn[256];
static void trig(void) { s32 s = 0, c = 4096 * 256; for (int i = 0; i < 256; i++) { sn[i] = (s16)(s >> 8); s32 ns = s + (s32)((c >> 4) * 1608 >> 12) ; /* 2*pi/256 = .024544 = 1608/65536 */ c -= (s32)((ns >> 4) * 1608 >> 12); s = ns; } }
#define SIN(a) sn[(a) & 255]
#define COS(a) sn[((a) + 64) & 255]
static u32 crc_check(void) { static u8 b[4096]; u32 x = 12345, c = ~0u; for (int i = 0; i < 4096; i++) { x = x * 1103515245u + 12345u; b[i] = (u8)(x >> 16); }
   for (int i = 0; i < 4096; i++) { c ^= b[i]; for (int k = 0; k < 8; k++) c = (c >> 1) ^ (0xEDB88320u & (0u - (c & 1))); } 
   s32 q = 1000003; for (int i = 1; i < 300; i++) q = q / i * i + (q % i) * 7 - i; return ~c ^ (u32)q; }
static u8 xfer(u8 v) { int t; R8(0x1F801040) = v; for (t = 0; t < 4000 && !(R16(0x1F801044) & 2); t++) ; u8 r = R8(0x1F801040); for (t = 0; t < 300; t++) __asm__ volatile("nop"); return r; }
static u16 pad(void) { R16(0x1F80104A) = 0x40; R16(0x1F801048) = 0x0D; R16(0x1F80104E) = 0x88; R16(0x1F80104A) = 0x1003; for (int t = 0; t < 300; t++) __asm__ volatile("nop");
   xfer(1); u8 id = xfer(0x42); u8 ok = xfer(0); u8 lo = xfer(0), hi = xfer(0); R16(0x1F80104A) = 0; (void)id; return ok == 0x5A ? (u16)~(lo | hi << 8) : 0; }
static void sound(void) { int i; R16(0x1F801DAA) = 0; for (i = 0; i < 1000; i++) __asm__ volatile("nop"); R16(0x1F801DAA) = 0xC000; R16(0x1F801D80) = 0x3FFF; R16(0x1F801D82) = 0x3FFF;
   R16(0x1F801DAC) = 4; R16(0x1F801DA6) = 0x1000 >> 3; static const u8 blk[16] = { 0x02, 0x07, 0x77,0x77,0x77,0x77,0x77,0x77,0x77, 0x99,0x99,0x99,0x99,0x99,0x99,0x99 };
   for (i = 0; i < 16; i += 2) R16(0x1F801DA8) = blk[i] | blk[i + 1] << 8; R16(0x1F801DAA) = 0xC010; for (i = 0; i < 2000; i++) __asm__ volatile("nop"); R16(0x1F801DAA) = 0xC000;
   R16(0x1F801C00) = 0x2000; R16(0x1F801C02) = 0x2000; R16(0x1F801C04) = 0x047A; R16(0x1F801C06) = 0x1000 >> 3; R16(0x1F801C08) = 0x000F; R16(0x1F801C0A) = 0; R16(0x1F801C0E) = 0x1000 >> 3; R16(0x1F801D88) = 1; }
#define MTC2(v,r) __asm__ volatile("mtc2 %0,$" #r "\n nop\n nop" :: "r"(v))
#define CTC2(v,r) __asm__ volatile("ctc2 %0,$" #r "\n nop\n nop" :: "r"(v))
#define MFC2(v,r) __asm__ volatile("mfc2 %0,$" #r "\n nop\n nop" : "=r"(v))
static const s16 vt[8][3] = {{-1,-1,-1},{1,-1,-1},{1,1,-1},{-1,1,-1},{-1,-1,1},{1,-1,1},{1,1,1},{-1,1,1}};
static const u8 fc[6][4] = {{0,1,3,2},{5,4,6,7},{4,0,7,3},{1,5,2,6},{4,5,0,1},{3,2,7,6}};
static const u32 col[6] = {0x3030FF,0x30FF30,0xFF3030,0x30FFFF,0xFF30FF,0xFFFF30}; /* BGR */
static void cube(int a, int b) { s32 sa = SIN(a), ca = COS(a), sb = SIN(b), cb = COS(b); u32 p[8]; int i;
   /* rotation = X(b) * Y(a) */ s32 m[9] = { ca, 0, sa, (sb * sa) >> 12, cb, -(sb * ca) >> 12, -(cb * sa) >> 12, sb, (cb * ca) >> 12 };
   CTC2((m[0] & 0xFFFF) | m[1] << 16, 0); CTC2((m[2] & 0xFFFF) | m[3] << 16, 1); CTC2((m[4] & 0xFFFF) | m[5] << 16, 2); CTC2((m[6] & 0xFFFF) | m[7] << 16, 3); CTC2(m[8], 4);
   CTC2(0, 5); CTC2(0, 6); CTC2(700, 7); CTC2(160 << 16, 24); CTC2(120 << 16, 25); CTC2(320, 26); CTC2(0, 27); CTC2(0, 28);
   for (i = 0; i < 8; i++) { MTC2(((vt[i][0] * 130) & 0xFFFF) | (vt[i][1] * 130) << 16, 0); MTC2(vt[i][2] * 130, 1); __asm__ volatile("nop\n nop\n .word 0x4A180001\n nop\n nop"); MFC2(p[i], 14); }
   for (i = 0; i < 6; i++) { s32 z; u32 c = col[i], d = (c >> 1) & 0x7F7F7F; MTC2(p[fc[i][0]], 12); MTC2(p[fc[i][1]], 13); MTC2(p[fc[i][2]], 14); __asm__ volatile("nop\n nop\n .word 0x4B400006\n nop\n nop"); MFC2(z, 24); if (z <= 0) continue;
      gpu_wait(); GP0 = 0x38000000 | c; GP0 = p[fc[i][0]]; GP0 = d; GP0 = p[fc[i][1]]; GP0 = d; GP0 = p[fc[i][2]]; GP0 = c; GP0 = p[fc[i][3]]; } }
void main(void) { u32 f = 0, good; int buf = 0, spin = 0; u16 was = 0; static int presses; R32(0x1F801074) = 0; __asm__ volatile("mfc0 $t0,$12\n nop\n lui $t1,0x4000\n or $t0,$t1\n mtc0 $t0,$12\n nop\n nop" ::: "t0", "t1");
   GP1 = 0; GP1 = 0x08000001; GP1 = 0x06000000 | 0x260 | (0x260 + 320 * 8) << 12; GP1 = 0x07000000 | 0x10 | 0x100 << 10; GP1 = 0x03000000; trig(); sound(); good = crc_check() == EXPECT;
   for (;;) {
#ifdef MODES   /* what films and high-resolution screens do: 24-bit, 320x480, 640x480, back */
      { static const u32 m[] = { 0x08000001, 0x08000011, 0x08000001, 0x08000025, 0x08000027, 0x08000001, 0x08000003, 0x08000001 }; if (f % 100 == 0) GP1 = m[f / 100 & 7]; }
#endif
      int oy = buf ? 240 : 0; gpu_wait(); GP0 = 0xE3000000 | oy << 10; GP0 = 0xE4000000 | (oy + 239) << 10 | 319; GP0 = 0xE5000000 | oy << 11; GP0 = 0xE1000000 | 1 << 10;
      GP0 = 0x02402010; GP0 = XY(0, oy); GP0 = XY(320, 240); u16 k = pad(); if (k & 0x4000 && !(was & 0x4000)) presses++; was = k; if (!(k & 0x1000)) spin++;
      cube(spin * 2, spin); rect(good ? 0x00FF00 : 0x0000FF, 8, 8, 24, 24); for (int i = 0; i < presses; i++) rect(0x00FFFF, 8 + i * 20, 212, 16, 16); rect(0xFFFFFF, (f * 2) % 312, 236, 8, 4);
      gpu_wait(); while (!(R32(0x1F801070) & 1)) ; R32(0x1F801070) = ~1u; GP1 = 0x05000000 | oy << 10; buf ^= 1; f++; } }
