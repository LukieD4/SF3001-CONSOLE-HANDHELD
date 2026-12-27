"""make_card.py : put everything the SF3000 card needs into the project's card/ folder"""
import json, shutil
from pathlib import Path
W = Path(__file__).resolve().parents[2]; C = W / 'card'; R = C / 'retroarch'
if C.exists(): shutil.rmtree(C)          # only ever holds generated files
for d in 'boot cores info system saves states playlists thumbnails config logs test recordings screenshots menu'.split():
    (R / d).mkdir(parents=True); (R / d / '.keep').write_bytes(b'')
def put(src, dst): dst.parent.mkdir(parents=True, exist_ok=True); shutil.copyfile(W / src, dst)
put('build/retroarch', R / 'retroarch'); put('port/launcher/start.sh', R / 'start.sh')
put('build/cores/pcsx_rearmed_libretro.so', R / 'cores/pcsx_rearmed_libretro.so')
put('port/card/pcsx_rearmed_libretro.info', R / 'info/pcsx_rearmed_libretro.info')
if (W / 'build/cores4/pcsx4all_libretro.so').exists(): put('build/cores4/pcsx4all_libretro.so', R / 'cores/pcsx4all_libretro.so'); put('port/psx4all/pcsx4all_libretro.info', R / 'info/pcsx4all_libretro.info')      # the second PlayStation emulator, on trial
put('build/cores/sf3000_colour_libretro.so', R / 'cores/sf3000_colour_libretro.so'); put('port/colour/sf3000_colour_libretro.info', R / 'info/sf3000_colour_libretro.info')
for n in ('16-bit', '32-bit'): (R / 'test' / (n + '.colour')).write_bytes(b'colour test\n')
put('port/config/PCSX-ReARMed/PCSX-ReARMed.opt', R / 'config/PCSX-ReARMed/PCSX-ReARMed.opt')
for f in ('cubedisc.cue', 'cubedisc.bin'): put('build/' + f, R / 'test' / f)
put('build/front/front', R / 'menu/front'); put('port/front/systems.txt', R / 'menu/systems.txt'); put('build/lang.txt', R / 'menu/lang.txt'); put('port/front/Vera-licence.txt', R / 'menu/Vera-licence.txt')
put('build/media/media', R / 'menu/media'); put('build/record/record', R / 'menu/record'); [put(f'port/media/fonts/{f.name}', R / 'menu/fonts' / f.name) for f in (W / 'port/media/fonts').iterdir()]
cfg = (W / 'port/retroarch.cfg').read_text() + '# First tests: show the speed on screen\nfps_show = "true"\n'
(R / 'retroarch.cfg').write_text(cfg, newline='\n'); (R / 'boot/retroarch.vt3').write_bytes(b'RetroArch\n')
sd = '/mnt/sdcard/retroarch/'
item = dict(path=sd + 'test/cubedisc.cue', label='Spinning cube test', core_path=sd + 'cores/pcsx_rearmed_libretro.so', core_name='Sony - PlayStation (PCSX ReARMed)', crc32='00000000|crc', db_name='SF3000 test.lpl')
items = [item] + [dict(item, path=sd + f'test/{n}.colour', label=f'Colour test, {n}', core_path=sd + 'cores/sf3000_colour_libretro.so', core_name='SF3000 (Colour Test)') for n in ('16-bit', '32-bit')]
(R / 'playlists/SF3000 test.lpl').write_text(json.dumps(dict(version='1.5', default_core_path='', default_core_name='', label_display_mode=0, right_thumbnail_mode=0, left_thumbnail_mode=0, sort_mode=0, items=items), indent=2), newline='\n')
put('build/libemu_vrt.so', C / 'cubegm/cores/libemu_vrt.so')
n = [f for f in C.rglob('*') if f.is_file()]; print(len(n), 'files,', round(sum(f.stat().st_size for f in n) / 1e6, 1), 'MB in', C)
