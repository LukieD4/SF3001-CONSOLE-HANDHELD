"""rec_over.py : inside the container (SYS_ADMIN). The real message service and the recorder over pictures of a game: messages and bars must be in the recording. /b/recbench/over = files. STILL: the game's picture does not change. "2" as argument: the console held the other way up, and a battery that is almost empty (red icon, flashing)."""
import array,mmap,os,shutil,struct,subprocess,sys,threading,time
O='/b/recbench/over'+(sys.argv+[''])[1]; shutil.rmtree(O,ignore_errors=True); os.makedirs(O); var=bytearray(open('/b/mix/fb.var','rb').read()); S={'g128':(128,427,16),'g256':(256,427,16),'g240':(240,427,16),'menu':(480,854,16),'deep':(480,854,32),'d240':(240,427,32)}
def pages(s):
    w,h,b=S[s]; n=w*h*b//8
    if s in ('g128','g256','menu'): d=open(f'/b/recbench/s_{s}.raw','rb').read(); return [d[i*n:i*n+n] for i in range(12)]
    out=[]
    for i in range(12):
        r=bytearray()
        for y in range(h):
            v=(y*255//h+i*8)&255; r+=(struct.pack('<H',(v>>3)<<11|(v>>2)<<5|31) if b==16 else bytes((255,v,v,255)))*w
        out.append(bytes(r))
    return out
P={s:pages(s) for s in S}
def back(d,b): a=array.array('H' if b==16 else 'I',d); a.reverse(); return a.tobytes()
def one(name,scr,rec,still,mix=None,turn=0,adc=158,joys=''):
    R=f'/tmp/o_{name}'; M=R+'/mnt/sdcard/retroarch/menu'; [os.makedirs(R+d,exist_ok=True) for d in ('/lib','/tmp','/dev','/osd','/sys/block/mmcblk0','/mnt/sdcard/retroarch/menu')]
    subprocess.run(f'cp /fw/rootfs/lib/*.so* {R}/lib/; cp /fw/rootfs/usr/lib/*.so* {R}/lib/ 2>/dev/null; cp /usr/bin/qemu-mipsel-static {R}/qemu; cp /b/record/record_test {R}/record.real; cp /b/record/rec_run {M}/record; cp /b/osd/osd.so /b/osd/see.so /b/osd/joys.so /b/battery/cubevol {R}/osd/; chmod 755 {R}/osd/cubevol {R}/record.real {M}/record; mknod -m 666 {R}/dev/null c 1 3',shell=True)
    open(M+'/settings.txt','w').write(f'theme=Ember\nrec={rec}\nrecsnd=0\n'); open(R+'/tmp/front_run','w').write('/mnt/sdcard/retroarch/cores/x.so\n/a.cue\n')
    def shape(s): w,h,b=S[s]; v=bytearray(var); struct.pack_into('<8I',v,0,w,h,w,h*3,0,0,b,0); return v
    v=shape(scr); open(R+'/tmp/fb.var','wb').write(v)
    with open(R+'/tmp/fb.raw','wb') as f: f.truncate(0xe11000)
    f=open(R+'/tmp/fb.raw','r+b'); m=mmap.mmap(f.fileno(),0); fv=open(R+'/tmp/fb.var','r+b'); B=[back(x,S[scr][2]) for x in P[scr]] if turn else P[scr]; n=len(B[0]); m[:n]=B[0]
    if turn: open(R+'/tmp/turn','w').write('1\n')
    e=dict(os.environ,OSD_ANY='1',END='16000',SCRIPT=f'0:{adc}:0,8000:{adc}:0:12,8300:{adc}:0,12000:{adc}:0',ORDERS='500:menu 0;6500:rec on;7500:toast note|Harbour Lights|Low Tide;13500:rec off',SLEEP='15000')
    if joys: e['JOYS']=joys
    p=subprocess.Popen(['unshare','-i','chroot',R,'/qemu','-cpu','74Kf','-E','LD_PRELOAD=/osd/osd.so:/osd/see.so'+(':/osd/joys.so' if joys else ''),'-E','LD_LIBRARY_PATH=/lib','/osd/cubevol'],env=e,stdout=open(f'{O}/{name}.txt','w'),stderr=subprocess.STDOUT); t=time.time(); k=0; s=scr
    while p.poll() is None and time.time()-t<30:
        k+=1; a=time.time()-t; to=mix if mix and a>9.2 else scr
        if to!=s: s=to; B=P[s]; n=len(B[0]); v=shape(s); fv.seek(0); fv.write(v); fv.flush()
        if not still or to!=scr or k<3: w,h,b=S[s]; q=k%3; m[q*n:q*n+n]=B[k%12 if not still else 0]; fv.seek(20); fv.write(struct.pack('<I',q*h)); fv.flush()
        time.sleep(.04)
    p.kill(); d=M[:-5]+'/screenshots'
    for x in os.listdir(d) if os.path.isdir(d) else []: shutil.copy(d+'/'+x,f'{O}/{name}.png')
    shutil.copy(R+'/tmp/osd.log',f'{O}/{name}.log'); d=M[:-5]+'/recordings'
    for x in os.listdir(d) if os.path.isdir(d) else []: shutil.copy(d+'/'+x,f'{O}/{name}.avi')
J=[('low','g128',0,0),('high','g256',1,0),('still','g256',1,1),('odd','g240',2,0),('deep','deep',1,0),('deepsmall','d240',2,0),('change','g256',1,0,'g128')]
if O[-1]=='2': J=[('t_low','g128',0,0,None,1),('t_high','g256',1,0,None,1),('t_odd','g240',2,0,None,1),('t_deep','deep',1,0,None,1),('t_still','g256',1,1,None,1),('empty','g256',1,0,None,0,120),('t_empty','g256',1,0,None,1,120),('t_menu','menu',0,0,None,1)]
if O[-1]=='4': J=[(n,s,1,1,None,k,158,'9500:200,9600:208,9750:0') for k in (0,1) for n,s in ((f'shot{k}','g256'),(f'shotdeep{k}','deep'))]      # screenshots, both ways up
if O[-1]=='3': J=[('empty','g256',1,0,None,0,120),('t_empty','g256',1,0,None,1,120)]
for i in range(0,len(J),4): T=[threading.Thread(target=one,args=j) for j in J[i:i+4]]; [x.start() for x in T]; [x.join() for x in T]
for j in J: print(j[0].ljust(10),'\n           '.join(l[:230] for l in open(f'{O}/{j[0]}.log',errors='replace').read().split('\n') if '[record]' in l or 'recording' in l or 'rror' in l))
