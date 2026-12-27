"""convert.py FROM [TO] : turn the console's recordings into small MP4 files with FFmpeg.
FROM is a card (F:/), a folder or one .avi. TO defaults to the project's recordings folder. The originals are left alone."""
import subprocess, sys
from pathlib import Path
if len(sys.argv) not in (2, 3): sys.exit(__doc__)
src = Path(sys.argv[1]); out = Path(sys.argv[2]) if len(sys.argv) > 2 else Path(__file__).resolve().parents[2] / 'recordings'
if (src / 'retroarch/recordings').is_dir(): src = src / 'retroarch/recordings'
files = [src] if src.is_file() else sorted(src.glob('*.avi'))
if not files: sys.exit(f'no recordings in {src}')
out.mkdir(parents=True, exist_ok=True); bad = 0
def seconds(f):
    p = subprocess.run(['ffprobe', '-v', 'error', '-select_streams', 'v:0', '-show_entries', 'stream=duration', '-of', 'csv=p=0', str(f)], capture_output=True, text=True)
    try: return float(p.stdout.strip().strip(','))
    except ValueError: return 0

for f in files:
    dst = out / (f.stem + '.mp4'); tmp = out / (f.stem + '.part.mp4')
    # the console's clock starts at 1970 every time, so a new recording can have an old one's name: tell them apart by length
    n = 1
    while dst.exists() and seconds(f) and abs(seconds(dst) - seconds(f)) > 0.1: n += 1; dst = out / f'{f.stem} ({n}).mp4'
    if dst.exists(): print('already there:', dst); continue
    p = subprocess.run(['ffprobe', '-v', 'error', '-select_streams', 'v:0', '-show_entries', 'stream=r_frame_rate', '-of', 'csv=p=0', str(f)], capture_output=True, text=True)
    fps = p.stdout.strip().strip(',')
    # sharp pixels first, then the right picture shape
    vf = (f"fps={fps or 50},format=rgb24,scale=iw*4:ih*4:flags=neighbor,scale='trunc(960*dar/2)*2':960:flags=area+accurate_rnd+full_chroma_int"
          ":out_color_matrix=bt709:out_range=tv,setsar=1,format=yuv420p")
    r = subprocess.run(['ffmpeg', '-v', 'error', '-y', '-i', str(f), '-vf', vf, '-c:v', 'libx264', '-preset', 'medium', '-crf', '18', '-colorspace', 'bt709', '-color_primaries', 'bt709', '-color_trc', 'bt709', '-color_range', 'tv',
                        '-c:a', 'aac', '-b:a', '192k', '-movflags', '+faststart', str(tmp)])
    if r.returncode or not tmp.exists(): bad += 1; print('FAILED:', f); continue
    tmp.replace(dst); print(f'{f.name}: {f.stat().st_size / 1e6:.0f} MB -> {dst} {dst.stat().st_size / 1e6:.1f} MB')
sys.exit(bad > 0)
