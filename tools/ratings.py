"""ratings.py fetch | build | ask "Name" : the list of game ratings the console uses for Parental controls (port/front/ratings.txt).
fetch gets the facts into downloads/ratings (not uploaded). build turns them into the list, so it only has to be run again for new facts.
Sources: the ESRB files of libretro-database (CC BY-SA 4.0, so the list is too) and Wikidata (CC0), asked through the public service qlever.dev.
Level 0 safe, 1 questionable, 2 explicit. The ESRB's rating counts when there is one, as its Teen and Mature fit our levels; else the strictest of the other countries."""
import collections, json, re, sys, time, urllib.parse, urllib.request
from pathlib import Path
W = Path(__file__).resolve().parents[1]; D = W / 'downloads/ratings'; OUT = W / 'port/front/ratings.txt'
COMMIT = '75b018f679a938334ef4e3c4981e53ecfa6341fc'
# the names of port/front/systems.txt : libretro's file names, Wikidata's platforms
SYS = {'PlayStation': (['Sony - PlayStation'], ['Q10677']), 'Nintendo': (['Nintendo - Nintendo Entertainment System', 'Nintendo - Family Computer Disk System'], ['Q172742', 'Q135321']),
       'Super Nintendo': (['Nintendo - Super Nintendo Entertainment System'], ['Q183259']), 'Game Boy': (['Nintendo - Game Boy', 'Nintendo - Game Boy Color'], ['Q186437', 'Q203992']),
       'Game Boy Advance': (['Nintendo - Game Boy Advance'], ['Q188642']), 'Mega Drive': (['Sega - Mega Drive - Genesis', 'Sega - 32X', 'Sega - Master System - Mark III'], ['Q10676', 'Q1063978', 'Q209868'])}
PROPS = {'P852': 'esrb', 'P908': 'pegi', 'P914': 'usk', 'P853': 'cero', 'P8901': 'elspa', 'P2629': 'bbfc', 'P3156': 'acb', 'P3216': 'classind', 'P7327': 'oflc', 'P9866': 'grac'}
LEVEL = {('esrb', k): v for k, v in {'EC': 0, 'KA': 0, 'E': 0, 'E10+': 0, 'T': 1, 'M': 2, 'AO': 2, 'Early Childhood': 0, 'Kids to Adults': 0, 'Everyone': 0, 'Everyone 10+': 0, 'Teen': 1, 'Mature 17+': 2, 'Adults Only 18+': 2}.items()}
def level(system, label):
    if system == 'esrb': return LEVEL.get((system, label))
    if system == 'acb': return {'G': 0, 'G8+': 0, 'PG': 0, 'M': 1, 'M15+': 1, 'MA 15+': 2, 'R 18+': 2}.get(label)
    if system == 'cero' and label.startswith(('A', 'B', 'C', 'D', 'Z')) and not label.startswith('CERO'): return {'A': 0, 'B': 1, 'C': 1, 'D': 2, 'Z': 2}[label[0]]
    if system == 'oflc': return {'G': 0, 'PG': 0, 'M': 1, 'R13': 1, 'R16': 2, 'R18': 2}.get(label)
    if system == 'grac' and label == 'All' or label == 'PG certificate': return 0
    n = re.search(r'\d+', label); return None if not n or 'Everyone' in label else 0 if int(n[0]) < 11 else 1 if int(n[0]) < 15 else 2

# ---- names. port/front/age.h does exactly the same to the name of a file
LATIN = 'aaaaaaaceeeeiiiidnooooo ouuuuytsaaaaaaaceeeeiiiidnooooo ouuuuyty'      # U+00C0 to U+00FF
ROMAN = {'ii': '2', 'iii': '3', 'iv': '4', 'v': '5', 'vi': '6', 'vii': '7', 'viii': '8', 'ix': '9'}
def key(name):
    for c in '([':
        i = name.find(c, 1)
        if i > 0: name = name[:i]
    s = ''
    for c in name:
        o = ord(c); s += c.lower() if o < 128 and c.isalnum() else '' if c in "'’" else LATIN[o - 0xC0] if 0xC0 <= o < 0x100 else 'o' if c in 'Ōō' else 'u' if c in 'Ūū' else ' ' if o < 128 else ''
    t = [ROMAN.get(x, x) for x in s.split() if x not in ('the', 'and', 'a', 'an')]
    while len(t) > 1:
        if t[-1] in ('usa', 'europe', 'japan', 'pal', 'ntsc', 'us', 'eu') or re.fullmatch(r'(disc|disk|cd)\d', t[-1]): t.pop()
        elif len(t) > 2 and t[-2] in ('disc', 'disk', 'cd') and len(t[-1]) == 1 and t[-1].isdigit(): t = t[:-2]
        else: break
    if len(t) > 1 and t[-1] == '1': t.pop()
    return ''.join(t)
def main_title(name): m = re.match(r'(.+?)(?:: | - |:)', name); return m[1] if m else ''

def fetch():
    base = f'https://raw.githubusercontent.com/libretro/libretro-database/{COMMIT}/metadat/esrb/'; (D / 'libretro').mkdir(parents=True, exist_ok=True); (D / 'wikidata').mkdir(exist_ok=True)
    for names, _ in SYS.values():
        for n in names:
            f = D / f'libretro/esrb {n}.dat'
            if not f.exists(): f.write_bytes(urllib.request.urlopen(base + urllib.parse.quote(n + '.dat'), timeout=60).read())
    def ask(q):
        q = 'PREFIX wd: <http://www.wikidata.org/entity/> PREFIX wdt: <http://www.wikidata.org/prop/direct/> PREFIX rdfs: <http://www.w3.org/2000/01/rdf-schema#> PREFIX skos: <http://www.w3.org/2004/02/skos/core#> ' + q
        r = urllib.request.Request('https://qlever.dev/api/wikidata', urllib.parse.urlencode({'query': q}).encode(), {'Accept': 'application/sparql-results+json', 'User-Agent': 'retro-ratings-list/1.0'})
        b = json.load(urllib.request.urlopen(r, timeout=100))['results']['bindings']; time.sleep(.7); return [{k: v['value'].rsplit('/', 1)[-1] if v['type'] == 'uri' else v['value'] for k, v in x.items()} for x in b]
    on = 'VALUES ?p { ' + ' '.join('wd:' + q for _, qs in SYS.values() for q in qs) + ' } ?g wdt:P400 ?p . '; rated = []
    for p, n in PROPS.items(): rated += [dict(x, r=n) for x in ask(f'SELECT DISTINCT ?g ?p ?v WHERE {{ {on}?g wdt:{p} ?v }}')]; print(n, len(rated))
    lab = {x['v']: x['l'] for x in ask('SELECT ?v ?l WHERE { VALUES ?v { ' + ' '.join('wd:' + v for v in sorted({x['v'] for x in rated if x['v'][0] == 'Q'})) + ' } ?v rdfs:label ?l . FILTER(LANG(?l)="en") }')}
    (D / 'wikidata/rated.json').write_text(json.dumps([dict(g=x['g'], p=x['p'], r=x['r'], l=lab.get(x['v'], '')) for x in rated], ensure_ascii=False), encoding='utf-8')
    lang = ' || '.join(f'LANG(?n)="{l}"' for l in ('en', 'en-gb', 'mul', 'de', 'fr', 'es', 'it')); any_rating = 'VALUES ?r { ' + ' '.join('wdt:' + p for p in PROPS) + ' } ?g ?r ?v . '
    (D / 'wikidata/names.json').write_text(json.dumps(ask(f'SELECT DISTINCT ?g ?n WHERE {{ {{ SELECT DISTINCT ?g WHERE {{ {on}{any_rating} }} }} ?g rdfs:label|skos:altLabel ?n . FILTER({lang}) }}'), ensure_ascii=False), encoding='utf-8')

def build():
    names = collections.defaultdict(set); rated = collections.defaultdict(lambda: collections.defaultdict(list)); lists = {}; stats = []
    for x in json.loads((D / 'wikidata/names.json').read_text(encoding='utf-8')): names[x['g']].add(x['n'])
    for x in json.loads((D / 'wikidata/rated.json').read_text(encoding='utf-8')):
        v = level(x['r'], x['l'])
        if v is not None: rated[x['p']][x['g']].append((x['r'] == 'esrb', v))
    for s, (dats, plats) in SYS.items():
        facts = collections.defaultdict(list)      # full name : [(from the ESRB, level)]
        for n in dats:
            for name, r in re.findall(r'comment "(.*?)"\s*\n\s*esrb_rating "(.*?)"', (D / f'libretro/esrb {n}.dat').read_text(encoding='utf-8')):
                v = level('esrb', r)
                if v is not None: facts[re.sub(r'^(.*?), (The|A|An)\b', r'\2 \1', re.split(r' [(\[]', name)[0])].append((True, v))
        for p in plats:
            for g, rs in rated[p].items():
                for n in names[g]: facts[n] += rs
        pick = lambda rs: max(v for e, v in rs if e) if any(e for e, _ in rs) else max(v for _, v in rs)
        full = collections.defaultdict(list); short = collections.defaultdict(list)
        for n, rs in facts.items():
            k = key(n)
            if len(k) > 1: full[k] += rs
            if len(m := key(main_title(n))) > 3: short[m].append(pick(rs))
        L = {k: pick(rs) for k, rs in full.items()}
        for k, v in short.items(): L.setdefault(k, max(v))      # "Crash Bandicoot 2" for "Crash Bandicoot 2: Cortex Strikes Back"
        own = 0
        for line in (W / 'tools/ratings_own.txt').read_text(encoding='utf-8').splitlines():
            f = [x.strip() for x in line.split('|')]
            if len(f) == 3 and f[0] == s:
                k = key(f[2]); lv = 'safe questionable explicit'.split().index(f[1])
                if k not in L: L[k] = lv; own += 1
        lists[s] = L; c = collections.Counter(L.values()); stats.append(f'{s}: {len(L)} names, {c[0]} safe, {c[1]} questionable, {c[2]} explicit, {own} of them our own')
    out = ['# Age levels of games: 0 safe, 1 questionable, 2 explicit. Made by tools/ratings.py; names without spaces, small letters, sorted.', '# From libretro-database (CC BY-SA 4.0, github.com/libretro/libretro-database) and Wikidata (CC0). This list: CC BY-SA 4.0.']
    for s, L in lists.items(): out += [f'[{s}]'] + [f'{k} {L[k]}' for k in sorted(L)]
    OUT.write_text('\n'.join(out) + '\n', encoding='ascii', newline='\n'); print('\n'.join(stats)); print(OUT.stat().st_size, 'bytes')
if __name__ == '__main__':
    if sys.argv[1:2] == ['fetch']: fetch()
    elif sys.argv[1:2] == ['build']: build()
    elif sys.argv[1:2] == ['key']:
        for l in sys.stdin.buffer.read().decode('utf-8').splitlines(): print(key(l))
    else:
        s = ''; k = key(sys.argv[2])
        for l in OUT.read_text().splitlines():
            if l[0] == '[': s = l
            elif l.split(' ')[0] == k: print(s, l)
