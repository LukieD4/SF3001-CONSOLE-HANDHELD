"""steps.py START step... : steps are button names (a b x y up down left right start select menu), shot, quit"""
import sys
K=dict(select=1,start=8,up=0x10,right=0x20,down=0x40,left=0x80,l=0x400,r=0x800,x=0x1000,a=0x2000,b=0x4000,y=0x8000,menu=9)
t=int(sys.argv[1]); o=[]
for s in sys.argv[2:]:
    if s in K: o+=[f"{t}:k{K[s]:x}",f"{t+5}:k0"]; t+=20
    else: o.append(f"{t}:{s}"); t+=10
print("+".join(o))
