"""rec_match.py FOLDER : every picture of the recordings of rec_modes.py against the pages that were on the screen. A torn picture matches none of them well"""
import numpy as np,io,struct,sys
from PIL import Image
S={'g128':(128,427),'g256':(256,427),'menu':(480,854)}
def small(rgb): return np.asarray(Image.fromarray(rgb).convert('L').resize((214,120),Image.BOX)).astype(float)
L=[]; 
for s,(w,h) in S.items():
    d=np.fromfile(f'build/recbench/s_{s}.raw','<u2').reshape(12,h,w)
    for p in d: q=p[:,::-1].T.astype(int); L.append(small(np.stack([(q>>11)*255//31,(q>>5&63)*255//63,(q&31)*255//31],2).astype('uint8')))
L=np.stack(L)
for n in [f'{s}_{r}' for s in S for r in (0,1,2)]+['mix_1','mix_2','mix_3']:
    d=open(f'{sys.argv[1]}/{n}.avi','rb').read(); p=d.index(b'movi')+4; R=[]
    while p+8<=len(d):
        k,m=d[p:p+4],struct.unpack_from('<I',d,p+4)[0]
        if k==b'idx1': break
        if k[2:]==b'dc' and m: R.append(10*np.log10(65025/((L-small(np.asarray(Image.open(io.BytesIO(d[p+8:p+8+m])).convert('RGB'))))**2).mean((1,2)).min()))
        p+=8+m+(m&1)
    R=np.array(R); print(n.ljust(7),len(R),'pictures, worst match %.1f dB, middle %.1f, below 30 dB: %d'%(R.min(),np.median(R),(R<30).sum()))
