"""rec_lag.py FILE.avi.. : in a recording of the menu: how long after each menu sound does the picture change? And one strip of what was on the screen"""
import struct,io,subprocess,sys
import numpy as np
from PIL import Image,ImageDraw
for f in sys.argv[1:]:
    d=open(f,'rb').read(); p=d.index(b'movi')+4; v=[]
    while p+8<=len(d):
        k,n=d[p:p+4],struct.unpack_from('<I',d,p+4)[0]
        if k==b'idx1': break
        if k[2:]==b'dc': v.append(d[p+8:p+8+n])
        p+=8+n+(n&1)
    im=[(i/30,Image.open(io.BytesIO(x)).convert('RGB').resize((427,240))) for i,x in enumerate(v) if x]; g=[np.asarray(a.convert('L')).astype(int) for _,a in im]
    ch=[im[i][0] for i in range(1,len(im)) if np.abs(g[i]-g[i-1]).mean()>.25]
    pcm=subprocess.run(['C:/ffmpeg/bin/ffmpeg.exe','-v','error','-i',f,'-vn','-f','s16le','-ac','1','-ar','48000','-'],capture_output=True).stdout; s=np.frombuffer(pcm,'<i2').astype(float); e=np.sqrt((s[:len(s)//480*480].reshape(-1,480)**2).mean(1))
    on=[i*.01 for i in range(1,len(e)) if e[i]>40 and e[max(0,i-9):i].max()<25]
    print(f.split('/')[-1],'%.1f s;'%(len(v)/30),' '.join('%.2f>%s'%(t,next(('%+.2f'%(c-t) for c in ch if c>t-.25),'none')) for t in on))
