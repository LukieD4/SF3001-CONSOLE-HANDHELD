"""Turn captured framebuffer pages the way the panel shows them (quarter turn) and save PNGs."""
import glob, struct, sys, zlib
for f in sorted(glob.glob(sys.argv[1] + '/shot_*.raw')):
    d = open(f, 'rb').read(); px = struct.unpack('<%dH' % (480 * 854), d); rows = bytearray()
    for y in range(480):
        rows.append(0)
        for x in range(854):
            v = px[x * 480 + 479 - y]; rows += bytes(((v >> 11) * 255 // 31, (v >> 5 & 63) * 255 // 63, (v & 31) * 255 // 31))
    ch = lambda t, b: struct.pack('>I', len(b)) + t + b + struct.pack('>I', zlib.crc32(t + b))
    open(f[:-3] + 'png', 'wb').write(b'\x89PNG\r\n\x1a\n' + ch(b'IHDR', struct.pack('>IIBBBBB', 854, 480, 8, 2, 0, 0, 0)) + ch(b'IDAT', zlib.compress(bytes(rows))) + ch(b'IEND', b''))
    print(f[:-3] + 'png', len(set(px)), 'colours')
