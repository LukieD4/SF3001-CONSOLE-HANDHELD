"""poke.py SHM : plays osd.so's part on the music page: L1 + volume 3.5 s after the page opens (previous song), stop at 8 s"""
import mmap,struct,sys,time
H=80+900+900+160+160+152+8; p=sys.argv[1]
for _ in range(300):
    try:
        f=open(p,'r+b'); m=mmap.mmap(f.fileno(),H)
        if struct.unpack_from('<i',m,28)[0]==1 and m[80]: break
    except Exception: pass
    time.sleep(.05)
g=lambda o: struct.unpack_from('<i',m,o)[0]
def s(o,v): struct.pack_into('<i',m,o,v)
say=lambda w: print('[poke]',w,'song',g(68),'index',g(72),'pid',bool(g(4)),flush=True)
time.sleep(3.5); say('before'); s(H-12,g(H-12)+1); s(48,2); time.sleep(3.3); say('after L1 + volume'); time.sleep(1.2); s(48,5); time.sleep(1); say('after stop')
