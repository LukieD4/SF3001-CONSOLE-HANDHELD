"""vlc_try.py NAME.. : plays build/mix/NAME.avi in the PC's VLC without a window and keeps every 25th picture. Only its own VLC processes"""
import subprocess,sys,glob,os
from pathlib import Path
from collections import Counter
W=Path(__file__).resolve().parents[1]/'build/mix'; P=[]
for n in sys.argv[1:]:
    (W/n).mkdir(exist_ok=True); [os.remove(f) for f in glob.glob(str(W/n/'*.png'))]
    P.append(subprocess.Popen([__import__('os').environ.get('VLC', 'C:/Program Files/VideoLAN/VLC/vlc.exe'),'--ignore-config','--no-one-instance','-I','dummy','--no-audio','--vout=dummy','--video-filter=scene','--scene-path='+str(W/n),'--scene-ratio=25','--scene-format=png','--verbose=2','--file-logging','--logfile='+str(W/(n+'.log')),(W/(n+'.avi')).as_uri(),'vlc://quit']))
for p in P:
    try: print('exit',p.wait(45))
    except subprocess.TimeoutExpired: p.kill(); print('stopped after 45 s')
from PIL import Image
for n in sys.argv[1:]:
    print('==',n,Counter(Image.open(f).size for f in glob.glob(str(W/n/'*.png'))))
    L=open(W/(n+'.log'),encoding='utf-8',errors='replace').read().splitlines(); print(*[f'{c}x {l[:170]}' for l,c in Counter(l for l in L if any(k in l.lower() for k in ('error','size','resiz','reconf','lost','too late','format chang'))).most_common(16)],sep='\n')
