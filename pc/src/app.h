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

enum Section { ALBUM, MUSIC, MOVIES, BOOKS, GAMES, BIOSES, CARDPAGE, SECTIONS };
enum Kind { SHOTS, PHOTOS, RECS, SONGS, FILMS, BOOKKIND, KINDS /* what the console's media pages show */, GAME = KINDS, SAVED, BIOSFILE, ALLKINDS };
struct KindInfo { const wchar_t *name, *dirs[5], *ext; Section section; };
extern const KindInfo kindInfo[ALLKINDS];      // the same folders and file types as the console's port/front/lists.h

struct Entry { wstring path, name, folder, ext; Kind kind; unsigned long long size; long long time; int own = -1, level = -1; vector<wstring> with; /* files that belong to it */ int sys = -1, saves = 0; wstring game; /* a save: whose */ bool fixed = false; /* the factory's */ long long art = 0; /* a song: when the picture in "with" was made */ };      // own: what the file says by itself, level: what counts. 0 everyone, 1 teens, 2 18+, -1 not said
struct CardInfo { wstring root; unsigned long long free = 0, total = 0; wstring theme = L"Ocean"; bool sound = true, lock = false, flags = false /* its menu follows our marks */; wstring age; /* the console's Parental controls, "" when its menu has none */ std::set<wstring> mine; /* game folders our menu opens; the Original menu has the rest */ bool covers = false; /* its music page looks for a picture with the name of the song */ };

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
wstring swapIn(const wstring &f, const std::string &s);     // the whole new file or the old one, never half of one

enum Make { AS_IS, PICTURE, SONG, FILM, COMIC, UNPACK, BOOK };              // what has to be done to a file before the console can use it well
struct Pool;                                                // web.cpp: a pool that was looked up
struct Tube;                                                // tube.cpp: a video that was looked up
struct Item { wstring from, dir, name; unsigned long long size = 0, guess = 0; Make make = AS_IS; bool must = false; vector<wstring> pages; std::shared_ptr<Pool> pool; std::shared_ptr<Tube> tube; bool fit = true; bool game = false; vector<wstring> with; int hint = -1; bool art = false; /* a song that gets the picture of the plan */ };      // name: with its ending as it was; guess: size once made smaller
struct Plan { vector<Item> items; int same = 0, skipped = 0; wstring firstSkipped; int count[ALLKINDS] = {}; int bigFilms = 0, bigPictures = 0, bigComics = 0, bigSongs = 0, bigBooks = 0; unsigned long long full = 0, less = 0; vector<wstring> comic; wstring comicName, root; int level = -1; bool compare = false; int unread = 0; wstring whySkipped; vector<wstring> unsure; int songs = 0, bare = 0 /* without a picture, -1: not known */; vector<BYTE> cover; };      // level: how the new files are marked on the card root; compare: a backup, every copy is read again at the end; unread: files and folders that could not be read
Plan planUpload(const wstring &root, const vector<wstring> &paths, Section in, int hint = -1);      // slow for films: not on the window's thread
Plan planSave(const vector<wstring> &paths, const wstring &folder);
Plan planSaveGames(const vector<Entry> &games, const wstring &folder);
Plan planBackup(const wstring &root, const wstring &folder);
void choose(Plan &p, bool smaller);                         // settle what may be made smaller
struct Progress { std::atomic<bool> busy{false}, cancel{false}; std::atomic<unsigned long long> done{0}, total{0}; std::atomic<int> slow{0} /* tests only: ms to wait at every step */; std::mutex lock; wstring line, under, result; bool finished = false, bad = false; void say(const wstring &l, const wstring &u = L"") { std::lock_guard g(lock); line = l; under = u; } };
extern Progress progress;
bool startJob(Plan plan, wstring say);                      // say: "%d file%s uploaded" and so on
bool freeEnough(const wstring &folder, unsigned long long need, wstring &why);
wstring renameEntry(const wstring &root, const Entry &e, const wstring &name);   // "" when it worked, else why not
bool setCovers(const wstring &root, DWORD serial, vector<wstring> songs, vector<BYTE> jpeg);      // a job, like startJob
struct Slim { vector<Entry> list; unsigned long long now = 0, less = 0, least = 0; bool known = true; };      // less, least: the two sizes to choose from, as far as they can be told
Slim lookSlim(vector<Entry> list);                          // slow for many: not on the window's thread
bool makeSlim(const wstring &root, DWORD serial, vector<Entry> list, bool least);      // a job: replaces files on the card
bool coverShared(const wstring &song);                      // is there another song with that name, "Song.flac" next to "Song.mp3"?
wstring coverOf(const wstring &song);                       // where its picture goes: "Song.jpg"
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

// ---- games.cpp
struct System { const wchar_t *name, *folder, *ext; }; enum { SYSTEMS = 14 }; extern const System systems[SYSTEMS];
enum { NOGAME = -1, UNSURE = -2, NOTHERE = -3 /* a game, but not one that runs here */, BIOSIN = -4 /* an archive with a BIOS in it */ };
struct Found { wstring why; bool unpack = false; vector<wstring> with; unsigned long long size = 0; };      // why: goes on after the name, "is a PSP game"
bool mayBeGame(const wstring &path);                        // by its ending only
int gameOf(const wstring &path, bool here, int hint, Found &f);      // its place in systems, or one of the four above
int biosOf(const wstring &path, wstring &dir, wstring &file);
vector<wstring> discFiles(const wstring &path, wstring *missing = nullptr);
std::set<wstring> menuFolders(const wstring &root);
void scanGames(const wstring &root, vector<Entry> &out);
bool inOriginal(int sys, const wstring &file);              // does it need a line in the Original menu's list?
wstring originalList(const wstring &root, int sys, const vector<wstring> &add, const vector<wstring> &drop);      // file names. "" when done, else why not
extern std::atomic<unsigned long long> gameBytes;            // everything in the game folders, as last scanned

// ---- level.cpp
std::string utf8(const wstring &w);
void levelsBegin(const wstring &root);
int levelOwn(const wstring &root, const wstring &path);      // by the console's own rules. One thread at a time

// ---- convert.cpp. All give "" when it worked, else why not. part: how far, 0..1
typedef std::function<void(double)> Part;
struct Raster { int w = 0, h = 0; vector<BYTE> bgr; };
bool decodePicture(const vector<BYTE> &file, Raster &r, int widest, int longest);      // upright, on white; 0 = no limit, longest below 0: that much for the short side
vector<BYTE> encodeJpeg(const Raster &r, float quality, bool fine, bool grey = false);
vector<BYTE> encodePng(const Raster &r);
bool scaleRaster(Raster &r, int w, int h);
wstring coverOfRaster(Raster &r, vector<BYTE> &jpeg);
vector<BYTE> readAll(const wstring &path);
wstring makePicture(const wstring &from, const wstring &to, int longest);
wstring makeCover(const wstring &from, vector<BYTE> &jpeg);   // the small square one for a song
struct FilmFacts { bool known = false; int w = 0, h = 0; double seconds = 0, rate = 0; wstring codec; };
FilmFacts filmFacts(const wstring &path);
vector<BYTE> id3Parts(const wstring &path, vector<BYTE> *picture);
struct SongFacts { double seconds = 0; unsigned hertz = 0, channels = 0; }; SongFacts songFacts(const wstring &path);
void filmSize(const FilmFacts &f, bool least, int &w, int &h, double &fps, unsigned &video, unsigned &sound);
wstring makeFilm(const wstring &from, const wstring &to, const Part &part, bool least = false);
wstring makeSong(const wstring &from, const wstring &to, const Part &part, int kbps = 0);
void nameSong(const wstring &path, const wstring &title, const wstring &artist, const wstring &album, const vector<BYTE> &jpeg);
wstring joinFilm(const wstring &picture, const wstring &sound, const wstring &to, const Part &part);      // one file of two, as they are
wstring shrinkBook(const wstring &from, const wstring &to, bool least, const Part &part);      // shrink.cpp. No file is made when there is nothing to gain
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

// ---- tube.cpp
struct TubeLook { std::atomic<bool> cancel{false}; std::atomic<double> part{-1}; std::mutex lock; wstring line; void say(const wstring &s) { std::lock_guard g(lock); line = s; } };      // part: how far, below 0 when that is not known
struct TubeFacts { wstring error, full, title, artist; double seconds = 0; unsigned long long song = 0, film = 0, load = 0; int w = 0, h = 0; bool adult = false; vector<BYTE> cover; std::shared_ptr<Tube> tube; };      // song, film: about how large on the card, 0 when there is none; load: to download for the song
enum { SONG_RATE = 192 }; bool tubeAddress(const wstring &text, wstring &link); bool tubeReady();      // is yt-dlp on this PC?
bool vpnOn();                                               // does this PC reach the internet through a VPN?
TubeFacts lookUpTube(const wstring &link, TubeLook &look);  // gets yt-dlp first when it is not there
wstring makeTube(Tube &t, bool song, const wstring &to, bool inside, const Part &part);
extern int testVpn; extern wstring testTube, testTools;                         // tests only: a pretend site, and where yt-dlp is kept

// ---- update.cpp
struct Asset { wstring name; std::string sha; unsigned long long size = 0; };
struct NewFile { wstring path, patch; std::string sha, original; unsigned long long size = 0; };      // patch: made from the factory's own file on the card
struct Update { wstring error, app, notes; int build = 0; Asset exe, firmware; vector<NewFile> files; std::map<wstring, std::string> needs; };
Update lookUpUpdate();                                      // the newest release. Slow: not on the window's thread
int versionNumber(const wstring &v);
int cardBuild(const wstring &root);                         // 0: from before there were releases
int previousBuild(const wstring &root);                     // what going back would give (0: not known), -1 when there is nothing to go back to or the card was changed since
int skippedBuild(const wstring &root);                      // the user went back from this one: do not offer it by itself
void updateApp(const Update &u, std::function<void(wstring)> ready);
void updateCard(const wstring &root, DWORD serial, const Update &u);
void goBack(const wstring &root, DWORD serial);
wstring replaceApp(const wstring &target);
struct Clutter { vector<std::pair<wstring, unsigned long long>> files; vector<wstring> folders; };      // what nothing on the card uses any more
bool clutterMaybe(const wstring &root);                     // quick, by name only: is it worth a look?
Clutter findClutter(const wstring &root);                   // checks what is in the files. Slow: not on the window's thread
void cleanCard(const wstring &root, DWORD serial, const Clutter &c);      // takes away what was shown, and only if it is still the same
extern wstring updateSite;                                  // tests only: a pretend GitHub

// ---- thumbs.cpp
struct Thumb { int w = 0, h = 0; vector<unsigned> px; };    // premultiplied BGRA
void thumbsStart(HWND tell, UINT message);
void thumbsStop();
void thumbWant(const Entry &e);                             // newest wish first
bool thumbTake(wstring &key, Thumb &t);                     // finished ones
wstring thumbKey(const Entry &e);
vector<BYTE> songPicture(const wstring &path);               // a small copy of the one inside the file
bool songHasPicture(const wstring &path);                   // inside the file. COM has to be ready
void thumbsForget();                                        // drop wishes and let go of the card
