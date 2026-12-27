// SF3001 for Windows: what the parts share. Our own code.
#pragma once
#define UNICODE
#define _UNICODE
#define NOMINMAX
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <atomic>
#include <functional>
#include <map>
#include <memory>
#include <mutex>
#include <set>
#include <string>
#include <vector>
using std::wstring; using std::vector;

enum Section { ALBUM, MUSIC, MOVIES, BOOKS, CARDPAGE, SECTIONS };
enum Kind { SHOTS, PHOTOS, RECS, SONGS, FILMS, BOOKKIND, KINDS };
struct KindInfo { const wchar_t *name, *dirs[5], *ext; Section section; };
extern const KindInfo kindInfo[KINDS];      // the same folders and file types as the console's port/front/lists.h

struct Entry { wstring path, name, folder, ext; Kind kind; unsigned long long size; long long time; int own = -1, level = -1; };      // own: what the file says by itself, level: what counts. 0 everyone, 1 teens, 2 18+, -1 not said
struct CardInfo { wstring root; unsigned long long free = 0, total = 0; wstring theme = L"Ocean"; bool sound = true, lock = false, flags = false /* its menu follows our marks */; wstring age; /* the console's Parental controls, "" when its menu has none */ };

// ---- files.cpp
wstring findCard(const wstring &wanted);                    // "F:\" or "" when there is none
bool cardThere(const wstring &root);
CardInfo readCard(const wstring &root);
vector<Entry> scanCard(const wstring &root);
wstring folderFor(const wstring &root, Kind k);             // the folder the card already uses, or the usual one
int kindOf(const wstring &file, bool *made = nullptr);      // -1: no use for it; made: only after converting
extern const wchar_t *const alsoExt[KINDS];                 // file types the console cannot open, but we can convert
wstring sizeText(unsigned long long bytes);
wstring errorText(DWORD code);

enum Make { AS_IS, PICTURE, SONG, FILM, COMIC };              // what has to be done to a file before the console can use it well
struct Pool;                                                // web.cpp: a pool that was looked up
struct Item { wstring from, dir, name; unsigned long long size = 0, guess = 0; Make make = AS_IS; bool must = false; vector<wstring> pages; std::shared_ptr<Pool> pool; bool fit = true; };      // name: with its ending as it was; guess: size once made smaller
struct Plan { vector<Item> items; int same = 0, skipped = 0; wstring firstSkipped; int count[KINDS] = {}; int bigFilms = 0, bigPictures = 0, bigComics = 0; unsigned long long full = 0, less = 0; vector<wstring> comic; wstring comicName, root; int level = -1; };      // level: how the new files are marked on the card root
Plan planUpload(const wstring &root, const vector<wstring> &paths, bool inBooks);      // slow for films: not on the window's thread
Plan planSave(const vector<wstring> &paths, const wstring &folder);
Plan planBackup(const wstring &root, const wstring &folder);
void choose(Plan &p, bool smaller);                         // settle what may be made smaller
struct Progress { std::atomic<bool> busy{false}, cancel{false}; std::atomic<unsigned long long> done{0}, total{0}; std::atomic<int> slow{0} /* tests only: ms to wait at every step */; std::mutex lock; wstring line, under, result; bool finished = false, bad = false; void say(const wstring &l, const wstring &u = L"") { std::lock_guard g(lock); line = l; under = u; } };
extern Progress progress;
bool startJob(Plan plan, wstring say);                      // say: "%d file%s uploaded" and so on
bool freeEnough(const wstring &folder, unsigned long long need, wstring &why);
wstring renameEntry(const wstring &root, const Entry &e, const wstring &name);   // "" when it worked, else why not
DWORD cardSerial(const wstring &root);                      // 0 for a folder
wstring cardIsOurs(const wstring &root, DWORD serial);      // "" when it is certainly the same removable card with our menu, else why not
wstring setConsoleClock(const wstring &root, DWORD serial); // "" when set, else why not. Only on a removable card that is certainly ours
bool lockKnown(const wstring &root);                        // does the menu on the card have the 18+ lock?
wstring setLock(const wstring &root, DWORD serial, const wstring &pin);      // four digits, or "" to turn the lock off. "" when done, else why not
typedef vector<std::pair<wstring, int>> Marks;              // full path, level; -1 takes the mark away
wstring setMarks(const wstring &root, DWORD serial, const Marks &m);      // menu/flags.txt. "" when done, else why not
extern bool folderCards;                                    // tests only: a folder may stand in for a card
bool ejectCard(const wstring &root, wstring &why);
wstring workFolder();                                       // on the PC, for things being made

// ---- level.cpp
std::string utf8(const wstring &w);
void levelsBegin(const wstring &root);
int levelOwn(const wstring &root, const wstring &path);      // by the console's own rules. One thread at a time

// ---- convert.cpp. All give "" when it worked, else why not. part: how far, 0..1
typedef std::function<void(double)> Part;
struct Raster { int w = 0, h = 0; vector<BYTE> bgr; };
bool decodePicture(const vector<BYTE> &file, Raster &r, int widest, int longest);      // upright, on white; 0 = no limit
vector<BYTE> encodeJpeg(const Raster &r, float quality, bool fine);
vector<BYTE> readAll(const wstring &path);
wstring makePicture(const wstring &from, const wstring &to, int longest);
struct FilmFacts { bool known = false; int w = 0, h = 0; double seconds = 0, rate = 0; wstring codec; };
FilmFacts filmFacts(const wstring &path);
wstring makeFilm(const wstring &from, const wstring &to, const Part &part);
wstring makeSong(const wstring &from, const wstring &to, const Part &part);
wstring unpack(const wstring &archive, const wstring &folder);

// ---- comic.cpp
struct Word { wstring t; double x, y, w, h; };              // place as parts (0..1) of the page
struct ComicInfo { wstring title, source, description, rating; vector<wstring> artists, keywords; std::map<wstring, int> ratings; int pool = 0; std::string json; };
class ComicFile {
public:
    bool open(const wstring &path, int widest);             // widest 0: pages stay as they are
    wstring add(const vector<BYTE> &picture, const wstring &mark, wstring *words);
    bool finish(const ComicInfo &i); int pages() const; ComicFile(); ~ComicFile();
private: struct Inside; std::unique_ptr<Inside> in;
};
wstring makeComic(const vector<wstring> &pictures, const wstring &title, const wstring &to, int widest, const Part &part);

// ---- web.cpp
bool poolAddress(const wstring &text, wstring &host, int &number);
struct PoolFacts { wstring title, error; int pages = 0, left = 0; unsigned long long bytes = 0; std::map<wstring, int> ratings; std::shared_ptr<Pool> pool; };
PoolFacts lookUpPool(const wstring &host, int number, std::atomic<bool> &cancel);
wstring makePool(Pool &p, const wstring &to, int widest, const Part &part, wstring &note);
extern wstring testSite;                                    // tests only: a pretend site

// ---- update.cpp
struct Asset { wstring name; std::string sha; unsigned long long size = 0; };
struct NewFile { wstring path, patch; std::string sha, original; unsigned long long size = 0; };      // patch: made from the factory's own file on the card
struct Update { wstring error, app, notes; int build = 0; Asset exe, firmware; vector<NewFile> files; std::map<wstring, std::string> needs; };
Update lookUpUpdate();                                      // the newest release. Slow: not on the window's thread
int versionNumber(const wstring &v);
int cardBuild(const wstring &root);                         // 0: from before there were releases
int previousBuild(const wstring &root);                     // what going back would give (0: not known), -1 when there is nothing to go back to
int skippedBuild(const wstring &root);                      // the user went back from this one: do not offer it by itself
void updateApp(const Update &u, std::function<void(wstring)> ready);
void updateCard(const wstring &root, DWORD serial, const Update &u);
void goBack(const wstring &root, DWORD serial);
wstring replaceApp(const wstring &target);
extern wstring updateSite;                                  // tests only: a pretend GitHub

// ---- thumbs.cpp
struct Thumb { int w = 0, h = 0; vector<unsigned> px; };    // premultiplied BGRA
void thumbsStart(HWND tell, UINT message);
void thumbsStop();
void thumbWant(const Entry &e);                             // newest wish first
bool thumbTake(wstring &key, Thumb &t);                     // finished ones
wstring thumbKey(const Entry &e);
void thumbsForget();                                        // drop wishes and let go of the card
