"""avi_mix.py OUT.avi FILE:from:to ... : pieces of our recordings behind each other in one file, each with its own picture size (what a recording from the menu into a game looks like)"""
import struct,sys
def chunks(f):
    d=open(f,'rb').read(); p=2048
    while p+8<=len(d):
        t=d[p:p+4]; l=struct.unpack('<I',d[p+4:p+8])[0]
        if t not in (b'00dc',b'01wb'): return
        yield t,d[p+8:p+8+l]; p+=8+l+(l&1)
out=[]; head=None; frames=sound=0
for a in sys.argv[2:]:
    f,x,y=a.rsplit(':',2); x,y=int(float(x)*30),int(float(y)*30); n=m=0; head=head or bytearray(open(f,'rb').read(2048)); began=False
    for t,b in chunks(f):
        if t==b'00dc':
            if x<=n<y and (b or began): out.append((t,b)); began=True; frames+=1
            n+=1
        else:
            if x<=m<y: out.append((t,b)); sound+=len(b)//4
            m+=1
parts=[]; ix=[]; at=4
for t,b in out: ix.append(t+struct.pack('<III',16 if b else 0,at,len(b))); parts.append(t+struct.pack('<I',len(b))+b+(b'\0' if len(b)&1 else b'')); at+=len(parts[-1])
body=b''.join(parts); ix=b''.join(ix)
struct.pack_into('<I',head,4,2048+len(body)+8+len(ix)-8); struct.pack_into('<I',head,2040,len(body)+4); struct.pack_into('<I',head,48,frames)
i=head.index(b'vids'); struct.pack_into('<I',head,i+32,frames); i=head.index(b'auds'); struct.pack_into('<I',head,i+32,sound)
open(sys.argv[1],'wb').write(bytes(head)+body+b'idx1'+struct.pack('<I',len(ix))+ix); print(frames,'pictures,',sound/48000,'s of sound')
