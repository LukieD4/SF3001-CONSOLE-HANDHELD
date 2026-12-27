"""more_pdfs.py DIR : hand-made PDFs for the odd corners: old classic fonts without files, every filter, locked files, a broken table, small inside pictures, patterns, turned pages, Type 3 letters, CMYK, a formula"""
import base64, hashlib, struct, sys, zlib
D = sys.argv[1] + '/'
def rc4(k, d):
    s = list(range(256)); j = 0; o = bytearray()
    for i in range(256): j = (j + s[i] + k[i % len(k)]) & 255; s[i], s[j] = s[j], s[i]
    i = j = 0
    for c in d: i = (i + 1) & 255; j = (j + s[i]) & 255; s[i], s[j] = s[j], s[i]; o.append(c ^ s[(s[i] + s[j]) & 255])
    return bytes(o)
PAD = bytes.fromhex('28BF4E5E4E758A4164004E56FFFA01082E2E00B6D0683E802F0CA9FE6453697A')
def write(name, objs, lock=None, broken=False):
    """objs: number -> bytes or (dict bytes, stream)"""
    out = bytearray(b'%PDF-1.4\n%\xe2\xe3\xcf\xd3\n'); at = {}; key = None; extra = b''; ident = b'0123456789abcdef'
    if lock is not None:
        user, n = lock; h = hashlib.md5((b'owner' + PAD)[:32]).digest()
        for _ in range(50): h = hashlib.md5(h).digest()
        O = (user + PAD)[:32]
        for i in range(20): O = rc4(bytes(b ^ i for b in h[:n]), O)
        P = struct.pack('<i', -44); k = hashlib.md5((user + PAD)[:32] + O + P + ident).digest()
        for _ in range(50): k = hashlib.md5(k[:n]).digest()
        key = k[:n]; U = hashlib.md5(PAD + ident).digest()
        for i in range(20): U = rc4(bytes(b ^ i for b in key), U)
        U += bytes(16); objs = dict(objs); num = max(objs) + 1; extra = b'/Encrypt %d 0 R /ID [<%s> <%s>]' % (num, ident.hex().encode(), ident.hex().encode())
    for n, o in objs.items():
        at[n] = len(out)
        if isinstance(o, tuple):
            s = o[1]
            if key: s = rc4(hashlib.md5(key + struct.pack('<I', n)[:3] + b'\0\0').digest()[:min(16, len(key) + 5)], s)
            out += b'%d 0 obj\n<< %s /Length %d >>\nstream\n' % (n, o[0], len(s)) + s + b'\nendstream\nendobj\n'
        else: out += b'%d 0 obj\n%s\nendobj\n' % (n, o)
    if key: at[num] = len(out); out += b'%d 0 obj\n<< /Filter /Standard /V 2 /R 3 /Length %d /P -44 /O <%s> /U <%s> >>\nendobj\n' % (num, len(key) * 8, O.hex().encode(), U.hex().encode())
    x = len(out); m = max(at) + 1; out += b'xref\n0 %d\n0000000000 65535 f \n' % m
    for n in range(1, m): out += b'%010d 00000 n \n' % at[n] if n in at else b'0000000000 00001 f \n'
    out += b'trailer\n<< /Size %d /Root 1 0 R %s >>\nstartxref\n%d\n%%%%EOF\n' % (m, extra, x + (777 if broken else 0)); open(D + name, 'wb').write(out[3 if broken else 0:])
def lzw(d):
    t = {bytes([i]): i for i in range(256)}; n = 258; w = 9; bits = [(256, 9)]; p = b''
    for c in d:
        q = p + bytes([c])
        if q in t: p = q; continue
        bits.append((t[p], w)); t[q] = n; n += 1; p = bytes([c])
        if n + 1 > (1 << w) and w < 12: w += 1
        if n >= 4094: bits.append((256, w)); t = {bytes([i]): i for i in range(256)}; n = 258; w = 9
    bits += [(t[p], w), (257, w)]; v = ''.join(format(a, f'0{b}b') for a, b in bits); v += '0' * (-len(v) % 8); return bytes(int(v[i:i + 8], 2) for i in range(0, len(v), 8))
def rle(d): o = bytearray(); [o.extend([len(d[i:i + 128]) - 1]) or o.extend(d[i:i + 128]) for i in range(0, len(d), 128)]; return bytes(o) + b'\x80'
ramp = bytes(v for y in range(32) for x in range(32) for v in (x * 8, y * 8, 128)); pred = b''.join(b'\x02' + bytes((ramp[y * 96 + i] - (ramp[(y - 1) * 96 + i] if y else 0)) & 255 for i in range(96)) for y in range(32))
C1 = rb'''q 1 0 0 1 50 700 cm BT /H 30 Tf 0 0 Td (Classic letters: Helvetica) Tj /T 24 Tf 0 -34 Td (Times with \(brackets\) and caf\351, fi\256) Tj /C 18 Tf 0 -28 Td (Courier: 0123456789 iiii WWWW) Tj /TB 20 Tf 0 -28 Td [(Bold) -500 (Times) 120 (kerned)] TJ /S 20 Tf 0 -28 Td (abgdp) Tj /Z 20 Tf 100 0 Td (4lu) Tj ET Q
q 60 0 0 60 50 470 cm /I1 Do Q q 60 0 0 60 130 470 cm /I2 Do Q q 60 0 0 60 210 470 cm /I3 Do Q q 60 0 0 60 290 470 cm /I4 Do Q q 60 0 0 60 370 470 cm /I5 Do Q q 40 40 -40 40 490 465 cm /I1 Do Q
0.1 0.8 0 0 k 50 380 80 60 re f 1 0 0 RG 4 w 150 380 80 60 re S [12 6] 0 d 1 J 250 380 80 60 re S [] 0 d 0 0 1 rg 350 380 m 390 440 l 430 380 l h f* 0 g 0 J
/Pattern cs /P1 scn 50 290 120 70 re f /P2 scn 190 290 120 70 re f 0 g q 330 290 120 70 re W n 390 325 m 390 325 l /SH2 sh Q
q 80 0 0 40 470 300 cm BI /W 8 /H 8 /BPC 1 /CS /G /F /AHx ID AA55AA55AA55AA55> EI Q q 0 0.5 0 rg 30 0 0 30 470 350 cm BI /W 8 /H 8 /IM true /F /AHx ID FF818181818181FF> EI Q
BT /T3 20 Tf 50 250 Td (ab ba) Tj ET /TN cs 0.7 scn 200 240 60 40 re f /PS cs 0.5 scn 270 240 60 40 re f /LB cs 60 50 -40 scn 340 240 60 40 re f /IX cs 1 scn 410 240 60 40 re f 0 g
1 j 10 w 60 170 m 100 220 l 140 170 l S 0 j 170 170 m 210 220 l 250 170 l S 2 j 280 170 m 320 220 l 360 170 l S 0 0 0 1 K 1 w 380 170 m 420 260 460 120 500 220 c S 0.2 w 50 150 m 550 150 l S
q /GS gs 1 0 0 rg 60 80 60 60 re f 0 0 1 rg 90 60 60 60 re f Q 1 Tr BT /H 40 Tf 200 80 Td (Outline) Tj ET 0 Tr BT 0.8 0.6 -0.6 0.8 420 60 Tm /H 24 Tf (Slope) Tj ET'''
font = lambda n: b'<< /Type /Font /Subtype /Type1 /BaseFont /%s %s >>' % (n, b'' if n in (b'Symbol', b'ZapfDingbats') else b'/Encoding /WinAnsiEncoding'); img = b'/Type /XObject /Subtype /Image /Width 32 /Height 32 /BitsPerComponent 8 /ColorSpace /DeviceRGB '
def doc(pages=1, rot=0):
    o = {1: b'<< /Type /Catalog /Pages 2 0 R >>', 2: b'<< /Type /Pages /Count %d /Kids [%s] /MediaBox [0 0 612 792] /Resources 3 0 R %s >>' % (pages, b' '.join(b'%d 0 R' % (100 + i) for i in range(pages)), b'/Rotate %d' % rot if rot else b''),
     3: b'<< /Font << /H 4 0 R /T 5 0 R /C 6 0 R /TB 7 0 R /S 8 0 R /Z 9 0 R /T3 10 0 R >> /XObject << /I1 11 0 R /I2 12 0 R /I3 13 0 R /I4 14 0 R /I5 15 0 R >> /Pattern << /P1 16 0 R /P2 << /PatternType 2 /Shading << /ShadingType 2 /ColorSpace /DeviceRGB /Coords [190 0 310 0] /Function 17 0 R >> >> >> /Shading << /SH2 << /ShadingType 3 /ColorSpace /DeviceRGB /Coords [390 325 0 390 325 60] /Function 17 0 R /Extend [true true] >> >> /ExtGState << /GS << /ca 0.5 >> >> /ColorSpace << /TN [/Separation /Spot /DeviceCMYK << /FunctionType 2 /Domain [0 1] /C0 [0 0 0 0] /C1 [0 1 1 0] /N 1 >>] /PS [/Separation /X /DeviceRGB 18 0 R] /LB [/Lab << /WhitePoint [0.95 1 1.09] >>] /IX [/Indexed /DeviceRGB 1 <000000 00AA44>] >> >>',
     4: font(b'Helvetica'), 5: font(b'Times-Roman'), 6: font(b'Courier'), 7: font(b'Times-Bold'), 8: font(b'Symbol'), 9: font(b'ZapfDingbats'),
     10: b'<< /Type /Font /Subtype /Type3 /FontBBox [0 0 1000 1000] /FontMatrix [0.001 0 0 0.001 0 0] /CharProcs << /sq 20 0 R /tr 21 0 R >> /Encoding << /Differences [97 /sq /tr] >> /FirstChar 97 /LastChar 98 /Widths [1000 1000] >>',
     11: (img + b'/Filter /FlateDecode', zlib.compress(ramp)), 12: (img + b'/Filter [/ASCII85Decode /FlateDecode] /DecodeParms [null << /Predictor 15 /Colors 3 /Columns 32 >>]', base64.a85encode(zlib.compress(pred)) + b'~>'), 13: (img + b'/Filter /LZWDecode', lzw(ramp)), 14: (img + b'/Filter [/ASCIIHexDecode /RunLengthDecode]', rle(ramp).hex().encode() + b'>'), 15: (img + b'/SMask 19 0 R /Filter /FlateDecode', zlib.compress(ramp)),
     16: (b'/PatternType 1 /PaintType 1 /TilingType 1 /BBox [0 0 20 20] /XStep 20 /YStep 20 /Resources << >>', b'1 0.5 0 rg 0 0 10 10 re f 0 0.5 1 rg 10 10 10 10 re f'), 17: b'<< /FunctionType 3 /Domain [0 1] /Bounds [0.5] /Encode [0 1 0 1] /Functions [<< /FunctionType 2 /Domain [0 1] /C0 [1 0 0] /C1 [1 1 0] /N 1 >> << /FunctionType 2 /Domain [0 1] /C0 [1 1 0] /C1 [0 0.6 0.2] /N 1 >>] >>',
     18: (b'/FunctionType 4 /Domain [0 1] /Range [0 1 0 1 0 1]', b'{ dup 0.4 gt { 0.2 exch 1 } { 0 0 0 } ifelse 3 1 roll exch }'), 19: (b'/Type /XObject /Subtype /Image /Width 2 /Height 1 /BitsPerComponent 8 /ColorSpace /DeviceGray', b'\xff\x40'), 20: (b'', b'1000 0 0 0 800 800 d1 0 0 800 800 re f'), 21: (b'', b'1000 0 0 0 800 800 d1 0 0 m 400 800 l 800 0 l f')}
    for i in range(pages): o[100 + i] = b'<< /Type /Page /Parent 2 0 R /Contents [%d 0 R] >>' % (300 + i); o[300 + i] = (b'/Filter /FlateDecode', zlib.compress(C1 if not i else b'BT /T 20 Tf 60 700 Td (Page %d) Tj ET' % (i + 1)))
    return o
write('Odd.pdf', doc(3)); write('Turned.pdf', doc(2, 90)); write('LockedOpen.pdf', doc(), (b'', 16)); write('LockedShut.pdf', doc(), (b'secret', 5)); write('BrokenTable.pdf', doc(2), None, True); open(D + 'NotPdf.pdf', 'wb').write(b'hello ' * 40); b = open(D + 'Odd.pdf', 'rb').read(); open(D + 'Half.pdf', 'wb').write(b[:len(b) // 2])
