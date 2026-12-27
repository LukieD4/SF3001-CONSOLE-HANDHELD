"""bump.py : one more build. The menu shows this number in its corner and writes it to the log. The build scripts of the menu call this; every update for the card has a freshly built menu, so the number stands for everything in it."""
import re
from pathlib import Path
f = Path(__file__).with_name('build_number.h'); n = int(re.search(r'BUILD (\d+)', f.read_text())[1]) + 1 if f.exists() else 1131
f.write_text(f'#define BUILD {n}      /* goes up by itself, see bump.py */\n', newline='\n'); print('build', n)
