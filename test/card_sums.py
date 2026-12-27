"""card_sums.py CARD OUT : sizes and fingerprints of cubegm, rootfs and retroarch (never the games)"""
import hashlib, json, os, sys
from concurrent.futures import ThreadPoolExecutor
c = sys.argv[1]; fs = [os.path.join(r, f) for d in ('cubegm', 'rootfs', 'retroarch') for r, _, n in os.walk(c + '/' + d) for f in n]
def one(p):
    try: return os.path.relpath(p, c).replace('\\', '/'), [os.path.getsize(p), hashlib.sha256(open(p, 'rb').read()).hexdigest()] if os.path.getsize(p) < 6e7 else [os.path.getsize(p), 'size only']
    except OSError as e: return p, ['error', str(e)]
with ThreadPoolExecutor(4) as x: o = dict(x.map(one, fs))
json.dump({'top': sorted(os.listdir(c)), 'files': o}, open(sys.argv[2], 'w')); print(len(o), 'files,', sum(1 for v in o.values() if v[0] == 'error'), 'unreadable', sorted(os.listdir(c)))
