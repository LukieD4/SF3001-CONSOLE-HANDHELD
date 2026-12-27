"""pin_video.py FILE.avi FROM TO REF [-v] : which parts of the passcode screen are missing in each picture, in the order they are drawn, without the fades. REF: a time at which all of it is there"""
import sys,io,numpy as np
sys.path.insert(0,'test'); from titles_video import frames
from PIL import Image
D=[(0,-1),(1,0),(0,1),(-1,0)]; B={'lock':(427,46,20,20),'Enter':(427,92,106,14),'8':(150,142,9,12),'9':(704,142,9,12),'L':(70,142,6,9),'R':(785,142,7,9),'hints':(427,456,110,9),'plate8':(110,142,20,24),'disc':(214,288-108,30,14)}
for i,(x,y) in enumerate(D): B[str(i)]=(214+x*56,288+y*56,9,12); B[str(4+i)]=(640+x*56,288+y*56,9,12); B['YBAX'[i]]=(640+x*95,288+y*95,7,9)
seq=['lock','Enter','disc','0','4','Y','1','5','B','2','6','A','3','7','X','plate8','8','9','L','R','hints']; P=[]
for t,b in frames(sys.argv[1]):
    if not float(sys.argv[2])<t<float(sys.argv[3]): continue
    im=Image.open(io.BytesIO(b))
    if im.size==(854,480): P.append((t,np.asarray(im.convert('L')).astype(float)))
ref=min(P,key=lambda f:abs(f[0]-float(sys.argv[4])))[1]; cut=lambda v,k:v[B[k][1]-B[k][3]:B[k][1]+B[k][3],B[k][0]-B[k][2]:B[k][0]+B[k][2]]
def there(v,k):      # 1: as in the reference, 0: gone
    a,r=cut(v,k),cut(ref,k); a=a-a.mean(); r=r-r.mean(); return float((a*r).sum()/(r*r).sum())
c={k:0 for k in seq}; n=0
for t,v in P:
    s={k:there(v,k) for k in seq}
    if not (s['Enter']>.9 or (s['lock']>.9 and s['disc']>.8)) or s['disc']<.8: continue
    n+=1; o=[k for k in seq if s[k]<.6]
    for k in o: c[k]+=1
    if '-v' in sys.argv: print('%.2f'%t,*['%s:%.2f'%(k,s[k]) for k in o])
print(n,'full pictures; missing:',c)
