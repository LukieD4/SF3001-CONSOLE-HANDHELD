"""sets.py OUT VBL TICKS : made-up achievement lists in the server's format. 1.json is for the test program irq.c (addresses of its counters), 2.json is as big as a usual list, 3.json as the biggest ones"""
import json, random, sys
from pathlib import Path
O = Path(sys.argv[1]); O.mkdir(parents=True, exist_ok=True); vbl, ticks = (int(x, 16) & 0x1fffff for x in sys.argv[2:4]); random.seed(3)
def item(n, title, mem, points=5): return dict(ID=n, MemAddr=mem, Title=title, Description='Made up', Points=points, Author='SF3001', Modified=1700000000, Created=1700000000, BadgeName='00000', Flags=3, Type=None, Rarity=50.0, RarityHardcore=10.0, BadgeURL='', BadgeLockedURL='')
def book(g, a, rich=''): (O / f'{g}.json').write_text(json.dumps(dict(Success=True, GameId=g, Title=f'Made up {g}', ConsoleId=12, ImageIconUrl='', RichPresenceGameId=g, RichPresencePatch=rich, Sets=[dict(AchievementSetId=g, GameId=g, Title=None, Type='core', ImageIconUrl='', Achievements=a, Leaderboards=[])])))
X = f'0xX{vbl:06x}'; T = f'0xX{ticks:06x}'
book(1, [item(11, 'Five seconds', '0=0.300.'), item(12, 'Hundred pictures', f'{X}>=100_d{X}<100'), item(13, 'Ticks | and é', f'{T}>=400_d{T}<400', 10), item(17, 'Changed fifty times', f'{X}!=d{X}.50.'), item(14, 'Never', f'{X}=4294967295'), item(15, 'Scratchpad', '0xH200010=77'), item(16, 'Counts 200 past 350', f'{X}>=350.200.')])
def cond(p):
    a = random.randrange(0x10000, 0x1f0000) & ~3 if random.random() < .5 else random.choice(pool); s = random.choice(['0xH', '0x ', '0xX', '0xH']); d = random.choice(['', '', 'd', 'p']); f = random.choice(['', '', '', '', 'R:', 'P:', 'N:', 'A:'])
    t = f'{f}{d}{s}{a:06x}={random.randrange(1, 250)}'; return (f'I:0xX{a:06x}&2097151_{t}' if random.random() < p else t) + random.choice(['', '', '', '.5.'] if f != 'A:' else [''])
def fix(l): return '_'.join(l + ['0xH010000=300'])      # can never be true
for g, n, m, p in ((2, 80, 20, .1), (3, 200, 50, .3)):
    pool = [random.randrange(0x10000, 0x1f0000) & ~3 for _ in range(300)]; book(g, [item(g * 1000 + i, f'No {i}', fix([cond(p) for _ in range(m)]) + (f'S{cond(p)}_{cond(p)}' if i % 4 == 0 else '')) for i in range(n)], 'Display:\nLevel @N(0xH012345)\n')
(O / 'games.txt').write_text('1\t/irqtest.exe\n2\t/usual\n3\t/biggest\n')
