"""package.py BUILD EXE OUT [NOTES] : makes the three files of a release: the PC app, SF3001-firmware.zip and update.json, which the PC app reads.
BUILD is what release/build.sh made. Only our own files go in: no factory program, no game, no setting."""
import hashlib, json, re, shutil, sys, zipfile
from pathlib import Path
W = Path(__file__).resolve().parents[1]; B, EXE, OUT = (Path(x) for x in sys.argv[1:4]); notes = sys.argv[4] if len(sys.argv) > 4 else ''
sha = lambda b: hashlib.sha256(b).hexdigest(); OUT.mkdir(parents=True, exist_ok=True)
build = int(re.search(r'BUILD (\d+)', (W / 'port/build_number.h').read_text())[1]); app = re.search(r'APP_VERSION "([\d.]+)"', (W / 'pc/src/version.h').read_text())[1]
files = {      # on the card : from. The menu itself comes last: its number says which version the card has
    'retroarch/cores/pcsx_rearmed_libretro.so': B / 'cores/pcsx_rearmed_libretro.so', 'retroarch/info/pcsx_rearmed_libretro.info': W / 'port/card/pcsx_rearmed_libretro.info',
    'cubegm/cores/libemu_vrt.so': B / 'launcher/libemu_vrt.so', 'rootfs/usr/lib/osd.so': B / 'osd/osd.so', 'retroarch/retroarch': B / 'retroarch',
    'retroarch/menu/systems.txt': W / 'port/front/systems.txt', 'retroarch/menu/ratings.txt': W / 'port/front/ratings.txt', 'retroarch/menu/lang.txt': B / 'lang.txt', 'retroarch/menu/Vera-licence.txt': W / 'port/front/Vera-licence.txt', **{f'retroarch/menu/fonts/{f.name}': f for f in sorted((W / 'port/media/fonts').iterdir())},
    'retroarch/menu/rcheevos-licence.txt': W / 'LICENSES/rcheevos-MIT.txt', 'retroarch/menu/record': B / 'record/record', 'retroarch/menu/media': B / 'media/media', 'retroarch/start.sh': W / 'port/launcher/start.sh', 'retroarch/menu/front': B / 'front/front'}
data = {k: v.read_bytes() for k, v in files.items()}
for k in files:
    if k.endswith(('.txt', '.sh', '.info')) or 'LICENSE' in k: data[k] = data[k].replace(b'\r\n', b'\n')
if f'SF3001-BUILD:{build}:'.encode() not in data['retroarch/menu/front']: sys.exit(f'the menu is not build {build}')
elf = [k for k in data if data[k][:4] == b'\x7fELF']; assert len(elf) == 7 and all(data[k][18] == 8 for k in elf), elf      # made for the console's processor
VOL = 'rootfs/usr/bin/cubevol'; patch = (W / 'release/cubevol.patch').read_bytes()
rows = [dict(path=VOL, patch='cubevol.patch', size=243716, sha256='af6777abe15026b4fa98dc251910cce34f76ca1d7a3b95ee80a7ff7417d0b5d8', original='0f77748c080d4814d41241613e43103ef4343cee06778841aab0eb5139211556')]
rows += [dict(path=k, size=len(d), sha256=sha(d)) for k, d in data.items()]
def add(z, name, d): i = zipfile.ZipInfo(name, (2026, 1, 1, 0, 0, 0)); i.compress_type = zipfile.ZIP_DEFLATED; i.external_attr = 0o644 << 16; z.writestr(i, d, compresslevel=9)
with zipfile.ZipFile(OUT / 'SF3001-firmware.zip', 'w') as z:
    for k, d in {'cubevol.patch': patch, **data, 'LICENSE': (W / 'LICENSE').read_bytes(), **{f'LICENSES/{f.name}': f.read_bytes() for f in sorted((W / 'LICENSES').iterdir())}}.items(): add(z, k, d)
shutil.copyfile(EXE, OUT / 'SF3001_PC_APPLICATION.EXE')
def asset(n): d = (OUT / n).read_bytes(); return dict(name=n, size=len(d), sha256=sha(d))
u = dict(format=1, build=build, app=app, tag=f'build-{build}-app-{app}', notes=notes, exe=asset('SF3001_PC_APPLICATION.EXE'), firmware=asset('SF3001-firmware.zip'), files=rows,
    needs={'cubegm/icube': '21eadc68edc6298137e941d4c50dadb4314fac0fc68f9856649284308b000522', 'cubegm/rkgame': '4d153888a91024b20e93ae2c00afff386bfc90cf12595f1a1a8fa88b5162ba91'})      # the factory firmware this was made for: v1.50
(OUT / 'update.json').write_text(json.dumps(u, indent=1), newline='\n'); print(u['tag'], len(rows), 'files,', u['firmware']['size'], 'bytes')
