# SF3001 for Windows

The console's menu for a PC: look through the card, upload, rename, delete, back up, eject. One file, `SF3001_PC_APPLICATION.EXE`, meant for the root of the card. Windows 10 or 11, nothing to install.

- `src/main.cpp` window, drawing, mouse and keys. `src/files.cpp` card, copying, ejecting. `src/thumbs.cpp` small pictures. `src/back.hlsl` the waves.
- `res/make.py` makes the icons from the console's own `port/front/assets.py`. Run it only after changing icons: `python -I res/make.py ../build/pc`
- `build.bat` makes `build/pc/SF3001_PC_APPLICATION.EXE` (Visual Studio with C++).
- `test/run.py` tests every control on a pretend card, `test/more.py picker|sizes|eject|real|idle` the rest. `real` only reads F:.

Rules it keeps: the same folders and file types as `port/front/lists.h` (the test compares them, so change both); copies, never moves; never writes over a file; a copy has another name until complete; games are never listed, opened or changed; colour and sounds follow the console's `settings.txt`.

`SF3001_PC_APPLICATION.EXE --card FOLDER` uses a folder instead of a card.

## Converting and comics (1.1)

- `src/convert.cpp` uses Windows' own parts: WebP, HEIC, AVIF, TIFF to JPEG; WMA to MP3; films to MP4 (H.264 Main, at most 854 x 480, 30 a second). HEIC, AVIF, HEVC, VP9 and AV1 need Windows' codec for them on that PC. A film that cannot be converted is copied as it was, and the app says so.
- Larger than the screen can show (photos over 2.5 MB, films over about 960 x 580): the app asks first. A converted file keeps the original's date, which is also how it is known again.
- `src/comic.cpp` makes comics (PDF): from CBZ/CBR/CB7/CBT, from pictures brought to Books, from pictures chosen in the Album (right-click). The words come from Windows' text recognition.
- `src/web.cpp`, the **Source: e621** button in Books: pools from e621.net and e926.net. One request a second, every picture checked, the pool's order, tags and ratings in the PDF (`rating:...` in Keywords, `metadata.json` attached). Pools with suggestive or explicit pages tagged as showing minors are refused. A pool link can also be pasted or dropped on the window.
- `test/convert.py pictures|films|songs|comics|pools`: `pools` uses a pretend site on this PC.

The console's clock (1.2): set when the card is found, then every 30 seconds while the window is open, and at eject. Only on a removable drive with `cubegm` and our own menu program in `retroarch/menu/front` (its contents are checked, not just its name), with the same volume number as at the start, and only if `clock.txt` is absent or in the menu's own form. It writes the same 13 bytes in place. The Card page says so only when it could not be set. Tests: `test/clock.py right|pace|wrong|drive_|swap`.

## Passcode (1.3)

The Card page sets, changes and turns off the passcode of the console's Parental controls (`setLock`), and shows which age is chosen there. The age itself is chosen on the console. The app itself has no lock.

Who may open films, books, photos, recordings and music is decided here (`setMarks`, `menu/flags.txt`): right-click, or the question at upload when a passcode is set. The console rates games itself. A mark wins over what a file says by itself (18+ in its name, the rating inside a PDF, the game of a screenshot); those rules are the console's own `port/front/level.h`, built into both. Renaming and deleting in the app keep the marks right; renaming in Explorer loses them. Test: `test/marks.py`.

It only writes on the same strict terms as the clock, and only when the menu on the card has the lock. Test: `test/passcode.py`.

Texts in the app are short on purpose: say what a button does, not how it works. The clock is only mentioned when it could not be set.
