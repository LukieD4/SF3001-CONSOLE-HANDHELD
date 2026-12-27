"""look_state.py FILE : what a saved place of pcsx4all holds: registers, events, interrupts, the BIOS stand-in's own notes"""
import struct, sys
d = open(sys.argv[1], 'rb').read()
if d[:7] == b'RASTATE': d = d[16:]
o = d.index(b'STv4 PCSX'); i = o + 32; ver = struct.unpack_from('<I', d, i)[0]; hs = 1 if len(sys.argv) < 3 else int(sys.argv[2]); i += 4 + hs + 38400
M = d[i:i + 0x200000]; i += 0x200000; R = d[i:i + 0x80000]; i += 0x80000; H = d[i:i + 0x10000]; i += 0x10000
g = struct.unpack_from('<34I', d, i); c0 = struct.unpack_from('<32I', d, i + 136); q = i + 136 + 128 + 128 + 128; pc, code, cyc, intr = struct.unpack_from('<4I', d, q); ic = struct.unpack_from('<64I', d, q + 16); io = struct.unpack_from('<I', d, q + 16 + 256)[0]
n = 'r0 at v0 v1 a0 a1 a2 a3 t0 t1 t2 t3 t4 t5 t6 t7 s0 s1 s2 s3 s4 s5 s6 s7 t8 t9 k0 k1 gp sp s8 ra lo hi'.split()
print(f'version {ver:x}, pc {pc:08x}, cycle {cyc}, interrupt bits {intr:08x}, next check {io}'); print(' '.join(f'{a}={b:08x}' for a, b in zip(n, g)))
print(f'status {c0[12]:08x} cause {c0[13]:08x} epc {c0[14]:08x}; I_STAT {struct.unpack_from("<I", H, 0x1070)[0]:08x} I_MASK {struct.unpack_from("<I", H, 0x1074)[0]:08x}')
for k in range(20):
    if intr >> k & 1: print(f'  event {k}: due in {(ic[2 * k] + ic[2 * k + 1] - cyc) & 0xffffffff}')
b = struct.unpack_from('<5I2i', R, 0x40000); print('jmp_int %x pad_buf %x %x %x heap %x' % b[:5]); print('SysIntRP', [hex(x) for x in struct.unpack_from('<8I', R, 0x40000 + 28 + 140)])
w = lambda a: struct.unpack_from('<I', M, a & 0x1ffffc)[0]
print('code at pc:', ' '.join(f'{w(pc - 16 + 4 * k):08x}' for k in range(12)))
sp = g[29]; print('stack:', ' '.join(f'{w(sp + 4 * k):08x}' for k in range(24))); print('at 0x1000:', ' '.join(f'{w(0x1000 + 4 * k):08x}' for k in range(4)))
