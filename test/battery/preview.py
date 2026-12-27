import sys; sys.path.insert(0,'test/battery'); from seepng import L
from PIL import Image, ImageDraw, ImageFont
f=ImageFont.truetype('C:/Windows/Fonts/segoeui.ttf',26)
def ov(n): return Image.frombytes('RGBA',(854,480),(L/f'{n}.raw').read_bytes(),'raw','BGRA')
def col(c): return Image.new('RGBA',(854,480),c)
bgs=[col((14,15,20,255)),Image.open(L/'bg.png').convert('RGBA'),col((255,255,255,255))]
W=1500; s=Image.new('RGB',(W,1330),(38,40,48)); d=ImageDraw.Draw(s)
def tile(names,bg,box,at,z):
    b=bg.copy()
    for n in names: b.alpha_composite(ov(n))
    c=b.crop(box).convert('RGB'); s.paste(c.resize((c.width*z,c.height*z),Image.LANCZOS),at)
for r,(p,t) in enumerate((('stock','Before'),('new','After'))):
    y=20+r*655; d.text((20,y),t,font=f,fill=(255,255,255))
    for i,k in enumerate(('100%','75%','50%','25%','10%','Charging')):
        for g in range(3): tile([f'{p}_b{i+1}_01500'],bgs[g],(770,0,854,42),(20+i*110-0 if 0 else 20+(i%2)*180,y+45+(i//2)*200+g*0) if g==9 else (20+(i%3)*180,y+45+(i//3)*290+g*88),2)
        d.text((20+(i%3)*180,y+45+(i//3)*290+264-8),k,font=ImageFont.truetype('C:/Windows/Fonts/segoeui.ttf',18),fill=(200,205,215))
    x=590
    for j,(n,g) in enumerate((('vol_02300',0),('vol_03300',0),('vol_03300',1),('vol_03300',2),('bri_01120',0),('bri_01120',1),('bri_01120',2))):
        tile([f'{p}_{n}'],bgs[g],(796,105,846,375),(x,y+45),2); x+=108
    tile([f'{p}_warn_{"21900"}'],bgs[1],(375,125,479,355),(x+8,y+45),1)
    d.text((x+2,y+285),'Battery empty',font=ImageFont.truetype('C:/Windows/Fonts/segoeui.ttf',18),fill=(200,205,215))
s.save(L/'white-look-preview.png')
