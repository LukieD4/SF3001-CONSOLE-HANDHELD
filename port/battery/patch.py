"""Adds the battery pop-up to the stock cubevol: patch.py STOCK CODE.bin ENTRY OUT"""
import hashlib, struct, sys
STOCK = "0f77748c080d4814d41241613e43103ef4343cee06778841aab0eb5139211556"
CAVE, CAVE_END = 0x399e0, 0x3a000   # unused padding between the program's code and its variables
CALL = 0x1980                       # main loop: jal draw
d = bytearray(open(sys.argv[1], "rb").read()); code = open(sys.argv[2], "rb").read(); entry = int(sys.argv[3], 16)
assert hashlib.sha256(d).hexdigest() == STOCK, "not the v1.50 cubevol"
assert not any(d[CAVE:CAVE_END]) and len(code) <= CAVE_END - CAVE, "no room"
size = len(d)
def put(off, old, new):
    assert struct.unpack_from("<I", d, off)[0] == old, hex(off); struct.pack_into("<I", d, off, new)
d[CAVE:CAVE + len(code)] = code
put(CALL, 0x0c000000 | 0x4067bc >> 2, 0x0c000000 | entry >> 2)
ph = 0x34 + 4 * 32                  # code segment: include the new code
put(ph + 16, 0x399e0, CAVE + len(code)); put(ph + 20, 0x399e0, CAVE + len(code))
put(ph + 32 + 20, 0xc68, 0xcc0)     # variables segment: 88 more bytes, zeroed at start
assert len(d) == size
open(sys.argv[4], "wb").write(d)
print("patched cubevol:", len(code), "bytes of new code,", hashlib.sha256(d).hexdigest())
