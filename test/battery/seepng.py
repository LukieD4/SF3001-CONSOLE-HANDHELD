"""seepng.py OUT NAME... : lays the overlay pictures build/look/NAME.raw over a game-like background, as the console does"""
import sys
from pathlib import Path
from PIL import Image
L=Path(__file__).resolve().parents[2]/'build/look'; bg=L/'bg.png'
def one(n,b=None):
    im=Image.frombytes('RGBA',(854,480),(L/f'{n}.raw').read_bytes(),'raw','BGRA')
    b=(Image.open(b or bg).convert('RGBA').resize((854,480))) ; b.alpha_composite(im); return b
if __name__=='__main__':
    ims=[one(n) for n in sys.argv[2:]]; c=2 if len(ims)>1 else 1; s=Image.new('RGB',(854*c,480*((len(ims)+c-1)//c)))
    for i,im in enumerate(ims): s.paste(im.convert('RGB'),(854*(i%c),480*(i//c)))
    s.save(L/sys.argv[1])
