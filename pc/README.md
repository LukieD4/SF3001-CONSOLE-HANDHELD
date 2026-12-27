# SF3001 for Windows

The console's menu for a PC: look through the card, upload, rename, delete, back up, eject. One file, `SF3001_PC_APPLICATION.EXE`, meant for the root of the card. Windows 10 or 11, nothing to install.

- `src/main.cpp` window, drawing, mouse and keys. `src/files.cpp` card, copying, ejecting. `src/thumbs.cpp` small pictures. `src/back.hlsl` the waves.
- `res/make.py` makes the icons from the console's own `port/front/assets.py`. Run it only after changing icons: `python -I res/make.py ../build/pc`
- `build.bat` makes `build/pc/SF3001_PC_APPLICATION.EXE` (Visual Studio with C++).
- `test/run.py` tests every control on a pretend card, `test/more.py picker|sizes|eject|real|idle` the rest. `real` only reads F:.

Rules it keeps: the same folders and file types as `port/front/lists.h` (the test compares them, so change both); copies, never moves; never writes over a file; a copy has another name until complete; games change only when you upload or delete one; colour and sounds follow the console's `settings.txt`.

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

## Games and BIOS (1.6)

**Games** lists the games by name, with a choice of console. A double click shows a game's saves, those of our menu and of the Original menu. Uploading, a copy to the PC, and deleting (asks first, the saves stay). `src/games.cpp`, test `test/games.py 1|2`.

- **Which console:** by the file's ending; `.bin`, `.iso`, `.pbp`, `.md` and `.zip` by what is in them. When that says nothing, the app asks. PSP games, discs that are too large and lone tracks are refused, with the reason.
- **Discs:** a `.cue` or `.m3u` brings its files along, into a folder of its own in `PS`. A packed disc and any `.7z` are unpacked. Zipped cartridges and arcade games stay zipped.
- **The Original menu** does not look into its folders. It shows what `<console>/filelist.csv` names, and reads that again when its date has changed. So the app adds a line there (file, name, name: with a missing name it shows the one of the line before) and takes it out when a game is deleted. PlayStation is left out, our own menu has that. `../test/factory_list.sh CARD` runs the factory's own code on such a list.
- The folders and types are the factory's; those our menu opens have to match `port/front/systems.txt` (the test compares them).

**BIOS** shows what the emulators can use and what is there. An uploaded file is known by its contents, size or name, and gets the name the emulator looks for: PlayStation in `retroarch/system`, the others in `cubegm/cores`. The factory's own files are neither replaced nor deleted.

## Pictures for songs (1.6)

Right-click one or more songs, "Set a picture...", or "Set picture..." in the question at upload. The app makes a small copy, the middle of the picture at 300 x 300 (the console shows 270 x 270), and puts it next to the song: `Song.jpg` for `Song.mp3`. The song itself is not changed, and it works for every type.

- The console looks for that file first (`cover_find` in `../port/media/music.c`), then for the picture inside the song, then for the folder's `cover.jpg`. An older console menu does not know it: the app looks for `%.*s.jpg` in `retroarch/menu/media`, asks for an update of the menu and leaves out the question at upload.
- At upload it says how many songs have no picture. A new one goes to those, or to all when each has one.
- Renaming, saving on the PC and deleting take the picture along. "Song.mp3" and "Song.flac" share one. "Remove its picture" brings back the song's own.
- Test: `test/covers.py 1|2`.

## YouTube (1.6)

**Source: YouTube** in Music and Movies, or paste or drop a link. The app looks the video up, shows its square picture, artist, length and size, and gets the song or the video. Only take what you are allowed to.

- **yt-dlp and Deno are not part of this app.** `src/tube.cpp` fetches them from their own releases on GitHub the first time (68 MB, the window says so), compares them with the SHA-256 sums published there, and keeps them in `%LOCALAPPDATA%\SF3001\tools`. Once a day, when something is looked up, it asks for a newer yt-dlp. Deno is the JavaScript engine that yt-dlp needs for YouTube.
- Only the video's number is taken from a link. yt-dlp runs without a window, settings, plugins or browser sign-ins, and ends with the app.
- **Songs** become MP3, 192 kbit/s, named "Artist - Title". The picture is a square one when YouTube has it, else the middle of the widest one without black bars, 300 x 300, as `Song.jpg` (inside the song for an older console menu).
- **Videos** are the best H.264 and AAC up to 480 lines. YouTube sends picture and sound apart; `joinFilm` copies them into one MP4 without converting. It does so by itself: Windows' Media Foundation finds no pictures in some of YouTube's files, and then waits for ever.
- YouTube sometimes answers "Sign in to confirm you're not a bot", mostly to VPNs. The app says so and does not work around it. No playlists, no live broadcasts.
- **VPN:** the window says when one is on, and a refusal then names it. `vpnOn` asks Windows which connection leads to the internet and looks at its kind and name; nothing is sent. A VPN inside a browser, on the router, or for some programs only is not seen. It is a warning: with a VPN that YouTube accepts everything works.
- Test: `test/tube.py songs|films|errors|tools|vpn`, with the real yt-dlp and a pretend YouTube; `test/tube.py real LINK` with YouTube itself, onto a made-up card.

## Making media smaller (1.6)

Right-click songs, films or books, "Make smaller...", then **Smaller** or **Smallest**. The question shows the size now and about what it becomes.

| | Smaller | Smallest |
|---|---|---|
| Songs, to MP3 | 160 kbit/s | 112 kbit/s |
| Films, to MP4 | fits 854 x 480, up to 1.6 Mbit/s | fits 640 x 360, up to 0.7 Mbit/s |
| Pictures in PDF and EPUB books | up to 1280 wide (1792 when the picture lies on its side) | up to 860 wide (1204) |

- The smaller file is made and checked on the PC, copied next to the old one, compared, and only then takes its place. A file is left alone when less than a tenth would be gained, when it cannot be converted, or when its new name is taken. Stop leaves the current file as it was. There is no undo.
- Kept: names, date, Parental controls mark, a `.srt` beside a film. A picture inside a song becomes `Song.jpg`. A film keeps one sound track and no built-in subtitles.
- Books (`src/shrink.cpp`): only pictures change; text, links and title are copied as they are. Windows then draws up to five pages of a PDF, old and new, and they must look alike. Locked or unusual PDFs are refused, and other kinds of book cannot be made smaller.
- At upload the question "Make it smaller for the console?" now comes for songs over 12 MB and PDF or EPUB books over 30 MB too.
- Test: `test/slim.py songs|films|books|upload`.

## Clean up (1.6)

A button on the Card page, there only when the card has something to clean up. It shows what it found and asks. It takes away the factory's `chkdsk.exe`, `Chkdsk.bat` and `bios/bisrv.asd` when their contents are exactly the factory's, and the folders `000` to `013` when nothing is in them, all only with the factory menu v1.50 on the card. The list is in `release/leftovers.json` and in `src/update.cpp`; the test compares them, so change both. Test: `test/clean.py`.

**Go back** is offered only while the card still has the build that the app installed. Another build may have come some other way, and the kept files would not fit beside it.

## Backup (1.6)

It never writes over a file on the PC. A save called `THESIM~1.SAV` can clash with the short name Windows gives another file: then the copy is called `THESIM~1 (2).SAV`, and the app says so. At the end every copy is compared with the card, and folders that could not be read are counted. Test: `test/backup.py`.
