"""img.py make FILE MB | check FILE : a small empty exFAT disk; and which clusters files use against what the disk's own list says"""
import struct,sys
SEC=512; SPC=8; CL=SEC*SPC
def make(f,mb):
    n=mb*2048; fat=128; count=(n-fat-2048)//SPC; fl=(count+2)*4//SEC+1; heap=(fat+fl+SPC)//SPC*SPC; count=(n-heap)//SPC; d=bytearray(n*SEC)
    b=bytearray(512); b[0:11]=b'\xeb\x76\x90EXFAT   '; struct.pack_into('<QQIIIIIIHHBBBBB',b,64,0,n,fat,fl,heap,count,0,0x1234abcd,0x100,0,9,3,1,0x80,0); b[510:]=b'\x55\xaa'
    bl=(count+7)//8; bc=(bl+CL-1)//CL; up=2+bc; root=up+1; struct.pack_into('<I',b,96,root)
    boot=bytearray(b)+(b'\0'*508+b'\0\0\x55\xaa')*8+bytes(1024); s=0
    for i,x in enumerate(boot):
        if i not in (106,107,112): s=((s<<31|s>>1)+x)&0xffffffff
    boot+=struct.pack('<I',s)*128; d[0:len(boot)]=boot; d[12*SEC:12*SEC+len(boot)]=boot
    F=[0xfffffff8,0xffffffff]+[i+1 for i in range(2,1+bc)]+[0xffffffff]*3; struct.pack_into('<%dI'%len(F),d,fat*SEC,*F); at=lambda c:(heap+(c-2)*SPC)*SEC
    for i in range(bc+2): d[at(2)+i//8]|=1<<i%8
    t=struct.pack('<128H',*[ord(chr(i).upper()) for i in range(128)]); d[at(up):at(up)+256]=t; s=0
    for x in t: s=((s<<31|s>>1)+x)&0xffffffff
    struct.pack_into('<BB18xIQ',d,at(root),0x81,0,2,bl); struct.pack_into('<B3xI12xIQ',d,at(root)+32,0x82,s,up,256); open(f,'wb').write(d)
def check(f):
    d=open(f,'rb').read(); fat,fl,heap,count,root=struct.unpack_from('<IIIII',d,80); flags=struct.unpack_from('<H',d,106)[0]; at=lambda c:(heap+(c-2)*SPC)*SEC; used=set(); files=[]; bm=None
    def chain(c,size,plain):
        o=[]
        k=(size+CL-1)//CL if size is not None else 1<<30
        while k>0 and 2<=c<count+2: o.append(c); k-=1; c=c+1 if plain else struct.unpack_from('<I',d,fat*SEC+c*4)[0]
        return o
    def walk(c,size,plain,name):
        nonlocal bm
        cl=chain(c,size,plain); used.update(cl); b=b''.join(d[at(x):at(x)+CL] for x in cl); i=0
        while i<len(b) and b[i]:
            if b[i]==0x81: q,s=struct.unpack_from('<IQ',b,i+20); bm=(q,s); used.update(chain(q,s,False))
            if b[i]==0x82: q,s=struct.unpack_from('<IQ',b,i+20); used.update(chain(q,s,False))
            if b[i]==0x85:
                k=b[i+1]; at_,=struct.unpack_from('<H',b,i+4); fl_,=struct.unpack_from('<B',b,i+33); v,=struct.unpack_from('<Q',b,i+40); q,s=struct.unpack_from('<IQ',b,i+52); nm=b''.join(b[i+32*j+2:i+32*j+32] for j in range(2,k+1)).decode('utf-16le')[:b[i+35]]
                if at_&16: walk(q,s,fl_&2,name+nm+'/')
                else: files.append((name+nm,s)); used.update(chain(q,s,fl_&2) if s else [])
                i+=32*k
            i+=32
    walk(root,None,False,''); m=b''.join(d[at(x):at(x)+CL] for x in chain(bm[0],bm[1],False)); on={i+2 for i in range(count) if m[i//8]>>i%8&1}
    print('   files:',files); print('   clusters of files that the list calls FREE: %d of %d;  called used without a file: %d;  dirty mark %d'%(len(used-on),len(used),len(on-used),flags>>1&1))
make(sys.argv[2],int(sys.argv[3])) if sys.argv[1]=='make' else check(sys.argv[2])
