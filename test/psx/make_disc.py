"""make_disc.py EXE OUT : wrap the test program in a PlayStation disc image (OUT.bin + OUT.cue)"""
import struct, sys
exe = open(sys.argv[1], 'rb').read(); cnf = b'BOOT = cdrom:\\TEST.EXE;1\r\nTCB = 4\r\nEVENT = 10\r\nSTACK = 801FFFF0\r\n'
b16 = lambda v: struct.pack('<H', v) + struct.pack('>H', v); b32 = lambda v: struct.pack('<I', v) + struct.pack('>I', v)
def rec(name, lba, size, d=0):
    r = b'\0' + b32(lba) + b32(size) + bytes([126, 12, 26, 0, 0, 0, 0]) + bytes([2 if d else 0, 0, 0]) + b16(1) + bytes([len(name)]) + name
    r += bytes(1 - len(name) % 2); return bytes([len(r) + 1]) + r
root = rec(b'\0', 22, 2048, 1) + rec(b'\1', 22, 2048, 1) + rec(b'SYSTEM.CNF;1', 23, len(cnf)) + rec(b'TEST.EXE;1', 24, len(exe))
total = 24 + (len(exe) + 2047) // 2048 + 200
pvd = bytearray(2048); pvd[0:7] = b'\1CD001\1'; pvd[8:40] = b'PLAYSTATION'.ljust(32); pvd[40:72] = b'SF3000TEST'.ljust(32); pvd[80:88] = b32(total); pvd[120:124] = b16(1); pvd[124:128] = b16(1); pvd[128:132] = b16(2048)
pvd[132:140] = b32(10); pvd[140:144] = struct.pack('<I', 18); r = rec(b'\0', 22, 2048, 1); pvd[156:156 + len(r)] = r; pvd[881] = 1
data = {16: bytes(pvd), 17: b'\xffCD001\1', 18: b'\1\0' + struct.pack('<I', 22) + b'\1\0\0\0', 22: root, 23: cnf}
for i in range(0, len(exe), 2048): data[24 + i // 2048] = exe[i:i + 2048]
bcd = lambda v: v // 10 * 16 + v % 10
with open(sys.argv[2] + '.bin', 'wb') as f:
    for n in range(total):
        t = n + 150; f.write(b'\0' + b'\xff' * 10 + b'\0' + bytes([bcd(t // 4500), bcd(t // 75 % 60), bcd(t % 75), 2]) + bytes([0, 0, 8, 0] * 2) + data.get(n, b'').ljust(2048, b'\0') + bytes(280))
open(sys.argv[2] + '.cue', 'w', newline='\n').write('FILE "cubedisc.bin" BINARY\n  TRACK 01 MODE2/2352\n    INDEX 01 00:00:00\n')
