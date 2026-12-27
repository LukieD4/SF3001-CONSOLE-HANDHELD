"""avi_frames.py FILE FROM TO OUT.png [columns] : every picture of a Motion JPEG recording between two times, with its time"""
import struct,io,sys
from PIL import Image,ImageDraw
d=open(sys.argv[1],'rb').read(); a,b=float(sys.argv[2]),float(sys.argv[3]); c=int(sys.argv[5]) if len(sys.argv)>5 else 4; p=2048; n=0; fr=[]
while p+8<len(d):
    t=d[p:p+4]; l=struct.unpack('<I',d[p+4:p+8])[0]
    if t not in (b'00dc',b'01wb'): break
    if t==b'00dc':
        if l and a<=n/30<=b: fr.append((n/30,Image.open(io.BytesIO(d[p+8:p+8+l])).convert('RGB')))
        n+=1
    p+=8+l+(l&1)
w,h=(480,270); s=Image.new('RGB',(c*(w+4),((len(fr)+c-1)//c)*(h+4)),'red')
for i,(t,im) in enumerate(fr):
    im=im.resize((w,h)); ImageDraw.Draw(im).text((200,4),'%.2f'%t,fill='yellow'); s.paste(im,(i%c*(w+4),i//c*(h+4)))
s.save(sys.argv[4]); print(len(fr))
