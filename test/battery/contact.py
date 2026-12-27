import sys; sys.path.insert(0,'test/battery'); from seepng import one,L
from PIL import Image
P=sys.argv[1]
s=Image.new('RGB',(1770,1420),(20,20,20)); x=0
for i in range(1,7): s.paste(one(f'{P}_b{i}_01500').convert('RGB').crop((754,0,854,50)).resize((200,100),0),(x,0)); x+=210
for r,k in enumerate(('vol','bri')):
    x=0
    for t in ('01120','01190','01230','01310','02300','03020','03060','03130','03200','03300','04500','07500'):
        im=one(f'{P}_{k}_{t}').convert('RGB').crop((784,105,854,375)); s.paste(im.resize((140,540),0),(x,105+r*545)); x+=146
x=0
for t in ('18000','18300','18700','19000','19400','21900'): s.paste(one(f'{P}_warn_{t}').convert('RGB').resize((285,160)),(x,1200)); x+=290
s.save(L/f'contact_{P}.png')
