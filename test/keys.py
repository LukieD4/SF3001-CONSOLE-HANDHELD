"""keys.py "tap words": makes a button script. A B Y X S(tart) E(select) q(R2) U D L R l r = a tap, digits*KEY = repeat, shot, wN = wait N pictures, hKN = hold K for N, quit"""
import re, sys
K = dict(A='2000', B='4000', Y='8000', X='1000', E='1', S='8', U='10', D='40', L='80', R='20', l='400', r='800', q='200'); f = int(sys.argv[2]) if len(sys.argv) > 2 else 12; out = []
for w in sys.argv[1].split():
    if w == 'shot': out.append(f'{f}:shot'); f += 2
    elif w == 'quit': out.append(f'{f}:quit')
    elif re.fullmatch(r'w\d+', w): f += int(w[1:])
    elif re.fullmatch(r'h\w\d+', w): out += [f'{f}:k{K[w[1]]}', f'{f + int(w[2:])}:k0']; f += int(w[2:]) + 3      # held
    else:
        m = re.fullmatch(r'(?:(\d+)\*)?(\w)', w)
        for _ in range(int(m[1] or 1)): out += [f'{f}:k{K[m[2]]}', f'{f + 3}:k0']; f += 6
print('+'.join(out))
