"""disc_print.py HASHES GAMES FILE|FOLDER... : which PlayStation games have achievements at RetroAchievements? Only reads: a few sectors and the main program of each disc.
HASHES and GAMES are their public lists (dorequest.php?r=hashlibrary&c=12 and r=gameslist&c=12), saved before. The fingerprint is theirs: MD5 of the main program's name and contents (rcheevos, rhash/hash_disc.c)."""
import hashlib, json, re, struct, sys
from pathlib import Path
class Disc:
    def __init__(s, p):
        if p.suffix.lower() == '.cue': m = re.search(r'FILE\s+"([^"]+)"', p.read_text(encoding='utf-8', errors='replace')); p = p.with_name(m[1])
        s.f = open(p, 'rb'); h = s.f.read(16); s.step, s.off = (2352, 24 if h[15] == 2 else 16) if h[:12] == b'\0' + b'\xff' * 10 + b'\0' else (2048, 0)
        if s.sector(16)[1:6] != b'CD001': raise ValueError('no CD file system found')
        r = s.sector(16)[156:190]; s.root = struct.unpack('<I', r[2:6])[0], struct.unpack('<I', r[10:14])[0]
    def sector(s, n): s.f.seek(n * s.step + s.off); return s.f.read(2048)
    def find(s, path):
        at, size = s.root; parts = [x for x in path.replace('/', '\\').split('\\') if x]
        for i, name in enumerate(parts):
            for k in range((size + 2047) // 2048):
                b = s.sector(at + k); o = 0; hit = None
                while o < 2048 and b[o]:
                    n = b[o + 33:o + 33 + b[o + 32]].decode('latin1').split(';')[0]
                    if n.upper() == name.upper(): hit = struct.unpack('<I', b[o + 2:o + 6])[0], struct.unpack('<I', b[o + 10:o + 14])[0]; break
                    o += b[o]
                if hit: break
            if not hit: return None
            at, size = hit
        return at, size
    def mark(s):
        c = s.find('SYSTEM.CNF'); name = 'PSX.EXE'
        if c:
            for l in s.sector(c[0])[:2047].split(b'\0')[0].decode('latin1').split('\n'):
                m = re.match(r'BOOT\s*=\s*(?:cdrom:)?\\*([^\s;]*)', l)
                if m: name = m[1]; break
        e = s.find(name)
        if not e: raise ValueError('main program not found: ' + name)
        at, size = e; h = s.sector(at)
        if h[:7] == b'PS-X EX': size = struct.unpack('<I', h[28:32])[0] + 2048
        d = b''.join(s.sector(at + i) for i in range((min(size, 64 << 20) + 2047) // 2048))[:size]; return hashlib.md5(name.encode('latin1') + d).hexdigest(), name
if __name__ == '__main__':
    H = json.load(open(sys.argv[1], encoding='utf-8')); H = H.get('MD5List', H); G = json.load(open(sys.argv[2], encoding='utf-8'))['Response']; files = []
    for a in map(Path, sys.argv[3:]): files += sorted(x for x in a.iterdir() if x.suffix.lower() in ('.iso', '.img', '.cue', '.bin')) if a.is_dir() else [a]
    cues = {(p.parent, re.search(r'FILE\s+"([^"]+)"', p.read_text(encoding='utf-8', errors='replace'))[1].lower()) for p in files if p.suffix.lower() == '.cue'}; n = yes = 0
    for p in files:
        if (p.parent, p.name.lower()) in cues: continue      # the .cue stands for it
        n += 1
        try: h, name = Disc(p).mark(); i = H.get(h); yes += bool(i); print(f"{'YES' if i else ' no'}  {p.stem[:58]:58} {name[:16]:16} {G.get(str(i), '?') if i else ''}")
        except Exception as e: print(f' ??  {p.stem[:58]:58} {e}')
    print(yes, 'of', n)
