# Releases and updates

## Making a release

1. **Build locally first if the console's programs changed.** The build scripts in `test/` raise the number in `port/build_number.h`; `python port/bump.py` does it by hand. If the PC app changed, raise `pc/src/version.h`.
2. **Push to `main`.** GitHub (`build.yml`) builds everything from scratch and puts it in the pre-release **test**. The PC app never offers that one.
3. **Try it on the console.**
4. **Actions > Release > Run workflow**, with one short line about what is new. The same files, not built again, become the newest release. The PC app offers it from then on.

A number that is already released is refused.

## What is in it

| File | What it is |
|---|---|
| `SF3001_PC_APPLICATION.EXE` | The PC app |
| `SF3001-firmware.zip` | Our programs for the card, for cards that already have SF3001. Not a first installation |
| `update.json` | What the PC app reads: numbers, sizes and SHA-256 of every file |

Never in it: games, saves, settings, the passcode, the choices made in Parental controls, and factory programs. The battery and volume pictures live inside the factory's `cubevol`, so they are published as `cubevol.patch`, which has only our own bytes. The PC app applies it to the copy on the card (`cubevol.py` describes the format).

## How the PC app updates (`pc/src/update.cpp`)

- Looks at `releases/latest/download/update.json` when it starts. It sends nothing about the user or the card.
- App first: the new program is downloaded and checked, waits for the old one to end, swaps the file and starts it.
- Card: same strict checks as for the clock and the passcode, plus factory firmware v1.50. Everything is checked on the PC, the old files go to `retroarch/previous`, the new ones are written as `.new` and read back from the card itself, then all are swapped, the menu last. Cut off halfway: it is offered again, and going back still gives the real old version.
- It only writes to the places in `allowed()`, whatever the list says.
- **Go back** (Card > Updates) restores the version before. That build is then not offered by itself again.
- The number on the card is the text `SF3001-BUILD:n:` in the menu program. Without it (up to 1144) the card counts as older than any release.

## Trying it here

    bash release/build.sh "$PWD/downloads" sf3000-sdk sf3000-ci-work "$(pwd -W)/build/release"
    for p in good app bad cut; do python pc/test/updates.py $p; done

A clean build takes about half a minute on the project's PC. `fetch.sh` downloads the exact sources in `sources.txt`.

The tests and card scripts that need the factory firmware v1.50 read the folder it is in from `firmware-path.txt` in the project folder (one line, not in the repository) or from `SF_FIRMWARE`.
