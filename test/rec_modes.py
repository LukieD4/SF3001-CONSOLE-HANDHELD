"""rec_modes.py : inside the container. The recorder alone in every mode on moving pictures: a game of 128 lines, one of 256, and the menu. /b/recbench/modes = the files"""
import mmap,os,shutil,signal,struct,subprocess,sys,threading,time
O='/b/recbench/modes'+''.join(sys.argv[1:])+os.environ.get('CPU',''); os.makedirs(O,exist_ok=True); var=bytearray(open('/b/mix/fb.var','rb').read()); S={'g128':(128,427),'g256':(256,427),'menu':(480,854)}
def pages(s): d=open(f'/b/recbench/s_{s}.raw','rb').read(); n=len(d)//12; return [d[i*n:i*n+n] for i in range(12)]
def one(name,scr,rec,snd,mix=None):
    R=f'/tmp/m_{name}'; [os.makedirs(R+d,exist_ok=True) for d in ('/lib','/tmp','/dev','/mnt/sdcard/retroarch/menu')]; subprocess.run(f'cp /fw/rootfs/lib/*.so* {R}/lib/; cp /usr/bin/qemu-mipsel-static {R}/qemu; cp /b/record/record_test {R}/record; mknod -m 666 {R}/dev/null c 1 3',shell=True)
    open(R+'/mnt/sdcard/retroarch/menu/settings.txt','w').write(f'theme=Ember\nrec={rec}\nrecsnd={snd}\n'); w,h=S[scr]; v=bytearray(var); struct.pack_into('<8I',v,0,w,h,w,h*3,0,0,16,0); open(R+'/tmp/fb.var','wb').write(v)
    with open(R+'/tmp/fb.raw','wb') as f: f.truncate(0xe11000)
    f=open(R+'/tmp/fb.raw','r+b'); m=mmap.mmap(f.fileno(),0); fv=open(R+'/tmp/fb.var','r+b'); B=pages(scr); n=len(B[0]); m[:n]=B[0]
    p=subprocess.Popen(['chroot',R,'/qemu','-cpu',os.environ.get('CPU','74Kf'),'-E','LD_LIBRARY_PATH=/lib','/record','/tmp/r.avi','menu' if scr=='menu' else 'game']+sys.argv[1:],stderr=open(f'{O}/{name}.txt','w')); t=time.time(); k=0; s=scr
    while time.time()-t<8:
        k+=1; to=mix[min(2,int((time.time()-t)*3/8))] if mix else scr
        if to!=s: s=to; B=pages(s); n=len(B[0]); w,h=S[s]; struct.pack_into('<8I',v,0,w,h,w,h*3,0,0,16,0); fv.seek(0); fv.write(v); fv.flush(); p.send_signal(signal.SIGUSR1 if s=='menu' else signal.SIGUSR2)
        q=k%3; m[q*n:q*n+n]=B[k%12]; fv.seek(20); fv.write(struct.pack('<I',q*h)); fv.flush(); time.sleep(.04)
    p.send_signal(signal.SIGTERM); p.wait(); shutil.copy(R+'/tmp/r.avi',f'{O}/{name}.avi')
J=[(f'{s}_{r}',s,r,r%2) for s in S for r in (0,1,2)]
J+=[('mix_1','menu',1,1,('menu','g128','menu')),('mix_2','menu',2,0,('menu','g128','menu')),('mix_3','g128',1,1,('g128','menu','g256'))]
for i in range(0,12,3): T=[threading.Thread(target=one,args=j) for j in J[i:i+3]]; [x.start() for x in T]; [x.join() for x in T]
for j in J: print(j[0].ljust(8),open(f'{O}/{j[0]}.txt').read().strip().replace('\n','\n         '))
