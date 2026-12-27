"""achieve_trial.py OUT : a made-up achievement list for every PlayStation game, to try the console and to measure the cost. Two can be earned (one minute, ten minutes of play), 80 are as heavy as a usual list and never come.
OUT gets games.txt (* = any game) and 900001.json. FIRST=pictures until the first one."""
import json, os, random, sys
from pathlib import Path
O = Path(sys.argv[1]); O.mkdir(parents=True, exist_ok=True); random.seed(5); G = 900001; pool = [random.randrange(0x10000, 0x1f0000) & ~3 for _ in range(300)]
def item(n, title, mem, points): return dict(ID=n, MemAddr=mem, Title=title, Description='Trial', Points=points, Author='SF3001', Modified=1700000000, Created=1700000000, BadgeName='00000', Flags=3, Type=None, Rarity=50.0, RarityHardcore=10.0, BadgeURL='', BadgeLockedURL='')
def cond(): d = random.choice(['', '', 'd', 'p']); f = random.choice(['', '', '', '', 'R:', 'P:', 'N:']); t = f"{f}{d}{random.choice(['0xH', '0x ', '0xX', '0xH'])}{random.choice(pool):06x}={random.randrange(1, 250)}"; return f'I:0xX{random.choice(pool):06x}&2097151_{t}' if random.random() < .1 else t
a = [item(1, 'First minute', f"0=0.{os.environ.get('FIRST', '3000')}.", 5), item(2, 'Ten minutes', '0=0.30000.', 10)] + [item(100 + i, f'Weight {i}', '_'.join([cond() for _ in range(20)] + ['0xH010000=300']), 0) for i in range(80)]
(O / f'{G}.json').write_text(json.dumps(dict(Success=True, GameId=G, Title='Trial achievements', ConsoleId=12, ImageIconUrl='', RichPresenceGameId=G, RichPresencePatch='', Sets=[dict(AchievementSetId=G, GameId=G, Title=None, Type='core', ImageIconUrl='', Achievements=a, Leaderboards=[])])))
(O / 'games.txt').write_text(f'{G}\t*\n'); print(len(a), 'achievements,', (O / f'{G}.json').stat().st_size, 'bytes')
