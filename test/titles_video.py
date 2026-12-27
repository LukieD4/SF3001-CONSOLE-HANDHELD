"""titles_video.py FILE.avi : looks in a recording for menu pictures at rest without their big title (icon bright, note or next line there, no title). Prints times"""
import struct,io,sys,numpy as np
from PIL import Image
from concurrent.futures import ProcessPoolExecutor
def frames(f):
    d=open(f,'rb').read(); p=2048; n=0
    while p+8<len(d):
        t=d[p:p+4]; l=struct.unpack('<I',d[p+4:p+8])[0]
        if t not in (b'00dc',b'01wb'): break
        if t==b'00dc':
            if l: yield n/30,d[p+8:p+8+l]
            n+=1
        p+=8+l+(l&1)
def look(a):
    t,b=a; im=Image.open(io.BytesIO(b))
    if im.size!=(854,480): return t,None
    v=np.asarray(im.convert('RGB')).min(2); return t,((v[256:292,196:234]>225).sum(),(v[246:283,254:700]>190).sum(),(v[285:300,254:700]>110).sum(),(v[122:162,194:234]>225).sum())
if __name__=='__main__':
    with ProcessPoolExecutor(6) as p: R=list(p.map(look,frames(sys.argv[1]),chunksize=40))
    M=[r for r in R if r[1]]; rest=[r for r in M if r[1][0]>60 and r[1][3]>60]; bad=[r for r in rest if r[1][1]<15]
    print(len(R),'pictures,',len(M),'of the large size,',len(rest),'with a list at rest,',len(bad),'without a title'); print(*['%.2f icon %d title %d note %d'%(t,a,b,c) for t,(a,b,c,_) in bad[:60]],sep='\n')
