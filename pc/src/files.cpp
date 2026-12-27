// The card's files: finding, listing, copying, renaming, ejecting. Copies only, never moves; never writes over a file.
#include "app.h"
#include <winioctl.h>
#include <shlobj.h>
#include <shlwapi.h>
#include <algorithm>
#include <filesystem>
#include <fstream>
#include <sstream>
#include <thread>
#include <ctime>
#include <bcrypt.h>
namespace fs = std::filesystem;

const KindInfo kindInfo[ALLKINDS] = {
    { L"Screenshots", { L"retroarch\\screenshots" }, L"png jpg jpeg bmp", ALBUM },
    { L"Photos",      { L"Photos", L"Photo", L"Pictures" }, L"jpg jpeg png bmp gif", ALBUM },
    { L"Recordings",  { L"retroarch\\recordings" }, L"avi", ALBUM },
    { L"Music",       { L"Music" }, L"mp3 flac ogg wav m4a aac", MUSIC },
    { L"Movies",      { L"Movies", L"Movie", L"Videos", L"Video" }, L"mp4 mkv avi mov m4v ts mpg mpeg webm flv 3gp vob m2ts", MOVIES },
    { L"Books",       { L"Books", L"Book", L"Ebooks", L"Ebook" }, L"epub pdf txt html htm fb2 md", BOOKS },
    { L"Games", {}, L"", GAMES }, { L"Saves", {}, L"", GAMES }, { L"BIOS", {}, L"", BIOSES } };
static const int DEEP = 3;      // folders inside folders the console looks into

static wstring lower(wstring s) { CharLowerBuffW(s.data(), (DWORD)s.size()); return s; }
static wstring extOf(const fs::path &p) { wstring e = p.extension().wstring(); return lower(e.empty() ? e : e.substr(1)); }
static bool inList(const wstring &ext, const wchar_t *list) { std::wistringstream s(list); wstring w; while (s >> w) if (w == ext) return true; return false; }
static fs::path longPath(const fs::path &p) { wstring s = p.wstring(); return s.size() < 240 || s.starts_with(L"\\\\") ? p : fs::path(L"\\\\?\\" + s); }
const wchar_t *const alsoExt[KINDS] = { L"", L"webp heic heif avif tif tiff jxl jfif jpe", L"", L"wma", L"wmv asf 3g2 mts", L"cbz cbr cb7 cbt" };
int kindOf(const wstring &file, bool *made)
{
    wstring e = extOf(file); if (made) *made = false;
    for (Kind k : { PHOTOS, SONGS, FILMS, BOOKKIND }) if (inList(e, kindInfo[k].ext)) return k; else if (inList(e, alsoExt[k])) { if (made) *made = true; return k; }
    return -1;
}
wstring sizeText(unsigned long long b)
{
    wchar_t t[40]; double v = (double)b;
    if (v >= 1e9) swprintf(t, 40, L"%.1f GB", v / 1e9); else if (v >= 1e6) swprintf(t, 40, v < 1e7 ? L"%.1f MB" : L"%.0f MB", v / 1e6); else swprintf(t, 40, L"%.0f KB", std::max(1.0, v / 1e3)); return t;
}
wstring errorText(DWORD code)
{
    switch (code) {
        case ERROR_DISK_FULL: case ERROR_HANDLE_DISK_FULL: return L"the card is full";
        case ERROR_WRITE_PROTECT: return L"the card is write-protected. Check the small switch on its adapter";
        case ERROR_NOT_READY: case ERROR_PATH_NOT_FOUND: case ERROR_NO_SUCH_DEVICE: case ERROR_DEV_NOT_EXIST: return L"the card or the file is no longer there";
        case ERROR_ACCESS_DENIED: return L"Windows does not allow it";
        case ERROR_SHARING_VIOLATION: case ERROR_LOCK_VIOLATION: return L"another program is using it"; }
    wchar_t *m = nullptr; FormatMessageW(FORMAT_MESSAGE_ALLOCATE_BUFFER | FORMAT_MESSAGE_FROM_SYSTEM | FORMAT_MESSAGE_IGNORE_INSERTS, nullptr, code, 0, (wchar_t *)&m, 0, nullptr);
    wstring s = m ? m : L"an unknown problem"; LocalFree(m); while (!s.empty() && (s.back() == L'\n' || s.back() == L'\r' || s.back() == L'.' || s.back() == L' ')) s.pop_back(); return s;
}

wstring swapIn(const wstring &f, const std::string &s)
{
    wstring n = fs::path(f).replace_extension(L".new").wstring(); HANDLE o = CreateFileW(n.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS, FILE_FLAG_WRITE_THROUGH, nullptr); if (o == INVALID_HANDLE_VALUE) return errorText(GetLastError());
    DWORD w = 0; bool ok = WriteFile(o, s.data(), (DWORD)s.size(), &w, nullptr) && w == s.size(); DWORD e = ok ? 0 : GetLastError(); CloseHandle(o);
    if (ok && !MoveFileExW(n.c_str(), f.c_str(), MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH)) { ok = false; e = GetLastError(); } if (!ok) DeleteFileW(n.c_str()); return ok ? L"" : errorText(e);
}

// ---- the card
bool folderCards = false;
static bool isFile(const wstring &p) { DWORD a = GetFileAttributesW(p.c_str()); return a != INVALID_FILE_ATTRIBUTES && !(a & FILE_ATTRIBUTE_DIRECTORY); }
static bool isDir(const wstring &p) { DWORD a = GetFileAttributesW(p.c_str()); return a != INVALID_FILE_ATTRIBUTES && a & FILE_ATTRIBUTE_DIRECTORY; }
bool cardThere(const wstring &r) { return !r.empty() && isFile(r + L"retroarch\\menu\\front") && isDir(r + L"cubegm"); }
static std::string menuFile(const wstring &r) { std::ifstream f(fs::path(r) / L"retroarch\\menu\\front", std::ios::binary); std::string b(8u << 20, 0); f.read(b.data(), b.size()); b.resize((size_t)f.gcount()); return b; }
static bool ourMenu(const wstring &r)      // not only the right names: the menu program itself has to be ours, and made for the console's processor
{
    if (!cardThere(r)) return false; auto b = menuFile(r);
    return b.size() > 20 && !memcmp(b.data(), "\x7f" "ELF\1\1", 6) && b[18] == 8 && !b[19] && b.find("[front] clock") != b.npos && b.find("clock.txt") != b.npos;
}
wstring findCard(const wstring &wanted)
{
    if (!wanted.empty()) { wstring w = wanted; if (w.back() != L'\\') w += L'\\'; return ourMenu(w) ? w : L""; }
    SetThreadErrorMode(SEM_FAILCRITICALERRORS, nullptr); wchar_t me[MAX_PATH] = L""; GetModuleFileNameW(nullptr, me, MAX_PATH);
    if (me[1] == L':') { wstring r(me, 3); if (GetDriveTypeW(r.c_str()) == DRIVE_REMOVABLE && ourMenu(r)) return r; }
    for (wchar_t d = L'D'; d <= L'Z'; d++) { wstring r = wstring(1, d) + L":\\"; if (GetDriveTypeW(r.c_str()) == DRIVE_REMOVABLE && ourMenu(r)) return r; }
    return L"";
}
DWORD cardSerial(const wstring &root) { DWORD n = 0; SetThreadErrorMode(SEM_FAILCRITICALERRORS, nullptr); return root.size() == 3 && GetVolumeInformationW(root.c_str(), nullptr, 0, &n, nullptr, nullptr, nullptr, 0) ? n : 0; }
static wstring ageText(const std::string &menu, const wstring &root);
CardInfo readCard(const wstring &root)
{
    CardInfo c; c.root = root; auto menu = menuFile(root); c.flags = menu.find("flags.txt") != std::string::npos; c.mine = menuFolders(root); { std::ifstream f(fs::path(root) / L"retroarch\\menu\\media", std::ios::binary); std::string b(8u << 20, 0); f.read(b.data(), b.size()); b.resize((size_t)f.gcount()); c.covers = b.find("%.*s.jpg") != std::string::npos; } c.lock = isFile(root + L"retroarch\\menu\\lock.txt"); c.age = ageText(menu, root); ULARGE_INTEGER a, t; if (GetDiskFreeSpaceExW(root.c_str(), &a, &t, nullptr)) { c.free = a.QuadPart; c.total = t.QuadPart; }
    std::ifstream f(fs::path(root) / L"retroarch\\menu\\settings.txt"); std::string l;
    while (std::getline(f, l)) { if (!l.empty() && l.back() == '\r') l.pop_back(); if (l.starts_with("theme=")) c.theme = wstring(l.begin() + 6, l.end()); if (l.starts_with("sound=")) c.sound = l[6] != '0'; }
    return c;
}
// ---- who may open what: menu/flags.txt, "LEVEL TAB PATH", read by the console's port/front/age.h
struct Less { bool operator()(const wstring &a, const wstring &b) const { return _wcsicmp(a.c_str(), b.c_str()) < 0; } }; typedef std::map<wstring, int, Less> Flags;      // paths as from the top of the card
static std::mutex flagLock; static wstring flagFile(const wstring &root) { return root + L"retroarch\\menu\\flags.txt"; }
static wstring readFlags(const wstring &root, Flags &m)
{
    std::ifstream f(fs::path(flagFile(root)), std::ios::binary); if (!f) return isFile(flagFile(root)) ? L"flags.txt on it cannot be read" : L""; std::string l;
    while (std::getline(f, l)) { if (!l.empty() && l.back() == '\r') l.pop_back(); if (l.size() < 3 || l[0] < '0' || l[0] > '2' || l[1] != '\t') continue; int n = MultiByteToWideChar(CP_UTF8, 0, l.data() + 2, (int)l.size() - 2, nullptr, 0); wstring w(n, 0); MultiByteToWideChar(CP_UTF8, 0, l.data() + 2, (int)l.size() - 2, w.data(), n); m[w] = l[0] - '0'; }
    return f.bad() ? L"flags.txt on it cannot be read" : L"";
}
static wstring writeMarks(const wstring &root, const Marks &marks, bool tidy)      // tidy: forget files that are gone
{
    std::lock_guard g(flagLock); Flags m; if (wstring why = readFlags(root, m); !why.empty()) return why; const Flags was = m;
    for (auto &[path, level] : marks) { wstring r = path.substr(std::min(root.size(), path.size())); for (wchar_t &c : r) if (c == L'\\') c = L'/'; m.erase(r); if (level >= 0) m[r] = level; }
    if (tidy) std::erase_if(m, [&](auto &x) { DWORD a = GetFileAttributesW(longPath(fs::path(root + x.first).make_preferred()).c_str()); return a == INVALID_FILE_ATTRIBUTES && (GetLastError() == ERROR_FILE_NOT_FOUND || GetLastError() == ERROR_PATH_NOT_FOUND); });
    if (m == was) return L""; std::string s; for (auto &[r, level] : m) s += std::to_string(level) + "\t" + utf8(r) + "\n"; return swapIn(flagFile(root), s);
}
wstring setMarks(const wstring &root, DWORD serial, const Marks &m) { if (wstring why = cardIsOurs(root, serial); !why.empty()) return why; return writeMarks(root, m, !progress.busy); }
wstring folderFor(const wstring &root, Kind k)
{
    for (auto d : kindInfo[k].dirs) if (d) { DWORD a = GetFileAttributesW((root + d).c_str()); if (a != INVALID_FILE_ATTRIBUTES && a & FILE_ATTRIBUTE_DIRECTORY) return root + d; }
    return root + kindInfo[k].dirs[0];
}
static void look(vector<Entry> &out, const wstring &dir, const wstring &folder, Kind k, int deep)
{
    WIN32_FIND_DATAW d; HANDLE h = FindFirstFileExW((dir + L"\\*").c_str(), FindExInfoBasic, &d, FindExSearchNameMatch, nullptr, FIND_FIRST_EX_LARGE_FETCH); if (h == INVALID_HANDLE_VALUE) return; vector<size_t> here; std::map<wstring, std::pair<wstring, long long>> art;
    do {
        wstring n = d.cFileName; if (n[0] == L'.') continue;
        if (d.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) { if (deep && !(d.dwFileAttributes & FILE_ATTRIBUTE_REPARSE_POINT)) look(out, dir + L"\\" + n, folder.empty() ? n : folder + L" / " + n, k, deep - 1); continue; }
        wstring e = extOf(n); if (k == SONGS && e == L"jpg") art[lower(n.substr(0, n.size() - 4))] = { dir + L"\\" + n, (long long)d.ftLastWriteTime.dwHighDateTime << 32 | d.ftLastWriteTime.dwLowDateTime }; if (!inList(e, kindInfo[k].ext)) continue; here.push_back(out.size());
        out.push_back({ dir + L"\\" + n, n.substr(0, n.size() - e.size() - 1), folder, e, k, (unsigned long long)d.nFileSizeHigh << 32 | d.nFileSizeLow, (long long)d.ftLastWriteTime.dwHighDateTime << 32 | d.ftLastWriteTime.dwLowDateTime });
    } while (FindNextFileW(h, &d)); FindClose(h);
    if (!art.empty()) for (size_t i : here) if (auto a = art.find(lower(out[i].name)); a != art.end()) out[i].with = { a->second.first }, out[i].art = a->second.second;      // "Song.jpg" is the picture of "Song.mp3"
}
vector<Entry> scanCard(const wstring &root)
{
    vector<Entry> all;
    for (int k = 0; k < KINDS; k++) for (auto d : kindInfo[k].dirs) if (d) look(all, root + d, L"", (Kind)k, DEEP);
    Flags m; wstring why; { std::lock_guard g(flagLock); why = readFlags(root, m); } levelsBegin(root);
    for (auto &e : all) { wstring r = e.path.substr(root.size()); for (wchar_t &c : r) if (c == L'\\') c = L'/'; auto f = m.find(r); e.own = levelOwn(root, e.path); e.level = f != m.end() ? f->second : e.own; }
    std::sort(all.begin(), all.end(), [](const Entry &a, const Entry &b) {
        bool pa = kindInfo[a.kind].section == ALBUM, pb = kindInfo[b.kind].section == ALBUM; if (pa != pb) return pa; if (!pa && a.kind != b.kind) return a.kind < b.kind;
        if (pa && a.time != b.time) return a.time > b.time; return StrCmpLogicalW(a.path.c_str(), b.path.c_str()) < 0; });
    scanGames(root, all); return all;
}

// ---- what goes where
static bool sameFile(const fs::path &a, unsigned long long size, const fs::path &b)      // same length and same date: already there
{
    std::error_code e; if (fs::file_size(b, e) != size || e) return false;
    auto x = fs::last_write_time(a, e), y = fs::last_write_time(b, e); return !e && std::chrono::abs(x - y) < std::chrono::seconds(3);
}
static void split(const wstring &name, wstring &stem, wstring &ext) { fs::path n(name); stem = n.stem().wstring(); ext = n.extension().wstring(); while (!stem.empty() && stem[0] == L'.') stem.erase(0, 1); if (stem.empty()) stem = L"file"; }      // the console skips names that start with a dot
static wstring newExt(const Item &i, const wstring &ext) { switch (i.make) { case PICTURE: return L".jpg"; case SONG: return L".mp3"; case FILM: return L".mp4"; case COMIC: return L".pdf"; default: { wstring e = lower(ext); return e == L".jfif" || e == L".jpe" ? L".jpg" : e == L".mts" ? L".m2ts" : ext; } } }      // the last three only go by another name
static bool sameDate(const fs::path &a, const fs::path &b) { std::error_code e; auto x = fs::last_write_time(a, e); if (e) return false; auto y = fs::last_write_time(b, e); return !e && std::chrono::abs(x - y) < std::chrono::seconds(3); }
static bool there(const Item &i)      // the same file, or what we made of it before (that keeps its date)
{
    wstring stem, ext; split(i.name, stem, ext); std::error_code e;
    for (int n = 1; n < 100; n++) {
        bool any = false; wstring s = n == 1 ? stem : stem + L" (" + std::to_wstring(n) + L")"; fs::path a = longPath(fs::path(i.dir) / (s + newExt({ .make = AS_IS }, ext))), b = longPath(fs::path(i.dir) / (s + newExt(i, ext)));
        if (fs::exists(a, e)) { any = true; if (sameFile(i.from, i.size, a)) return true; } if (i.make != AS_IS && fs::exists(b, e)) { any = true; if (sameDate(i.from, b)) return true; } if (!any) return false; }
    return false;
}
static const int PHOTO_SIDE = 1920; static const unsigned long long BIG_PHOTO = 2500000, BIG_COMIC = 30000000, BIG_SONG = 12000000; static const int SONG_KBPS[2] = { 160, 112 };
Plan planUpload(const wstring &root, const vector<wstring> &paths, Section in, int hint)
{
    Plan p; p.root = root; std::error_code e; vector<fs::path> pics; int others = 0; bool inBooks = in == BOOKS, inGames = in == GAMES || in == BIOSES; std::set<wstring> claimed;
    auto claim = [&](const fs::path &f) { for (auto &w : discFiles(f.wstring())) claimed.insert(lower(w)); };      // tracks come with their .cue, discs with their .m3u
    auto skip = [&](const wstring &n, const wstring &why) { if (!p.skipped++) p.firstSkipped = n, p.whySkipped = why; };
    auto play = [&](const fs::path &f, bool alone) {      // a game or a BIOS? true when it is settled here
        if (claimed.count(lower(f.wstring()))) return true; if (!mayBeGame(f.wstring())) return false; wstring n = f.filename().wstring(), dir, file; Item i; i.game = true; i.hint = hint; i.from = f.wstring();
        if (biosOf(f.wstring(), dir, file) >= 0) { i.name = file; i.dir = root + dir; i.size = i.guess = fs::file_size(f, e); fs::path to = fs::path(i.dir) / file; if (fs::exists(to, e)) { if (fs::file_size(to, e) == i.size) p.same++; else skip(n, biosOf(f.wstring(), dir, file) > 6 ? L"is already on the card, from the factory" : L"cannot replace the one on the card. Delete that first"); return true; } p.count[BIOSFILE]++; p.items.push_back(i); return true; }
        Found g; int s = gameOf(f.wstring(), inGames && (alone || !extOf(f).ends_with(L"bin")), hint, g); if (s == NOGAME) return false; if (s == UNSURE) { p.unsure.push_back(f.wstring()); return true; } if (s == NOTHERE) { if (!alone && !inGames) return false; skip(n, g.why); return true; }
        i.size = i.guess = std::max(g.size, 1ull); i.name = n; i.with = g.with; if (g.unpack) { i.make = UNPACK; i.must = true; p.count[s == BIOSIN ? BIOSFILE : GAME]++; p.items.push_back(i); return true; }
        fs::path base = root + systems[s].folder; auto same = [&](const wstring &from, const fs::path &d) { std::error_code q; auto z = fs::file_size(from, q); return !q && fs::file_size(longPath(d / fs::path(from).filename()), q) == z && !q; };
        if (g.with.empty()) { if (same(i.from, base)) { p.same++; return true; } i.dir = base.wstring(); }
        else for (int k = 1; ; k++) { fs::path d = base / (f.stem().wstring() + (k == 1 ? L"" : L" (" + std::to_wstring(k) + L")")); if (!fs::exists(longPath(d), e)) { i.dir = d.wstring(); break; } if (same(i.from, d) && std::all_of(g.with.begin(), g.with.end(), [&](auto &w) { return same(w, d); })) { p.same++; return true; } }      // a disc of several files has its own folder: "Track 01.bin" is a common name
        p.count[GAME]++; p.items.push_back(i); return true; };
    auto one = [&](const fs::path &f, const fs::path &rel, bool songs) {
        if (progress.cancel) return; bool made; int k = kindOf(f.wstring(), &made); wstring x = extOf(f), n = f.filename().wstring();
        if (n[0] == L'.' || x == L"ini" || x == L"db" || x == L"lnk") return;      // Windows' own odds and ends
        if (!songs && (!inBooks || x != L"md") && play(f, rel.empty())) return; if (inGames && !rel.empty()) return;      // a folder of games: their texts and pictures stay behind
        if (songs && k == PHOTOS) k = SONGS;                  // a cover next to its songs stays with them
        if (x == L"srt") k = FILMS;                           // subtitles go beside their film
        if (k < 0) { if (!p.skipped++) p.firstSkipped = n; return; }
        Item i; i.from = f.wstring(); i.name = n; i.size = i.guess = fs::file_size(f, e); if (e) { e.clear(); if (!p.skipped++) p.firstSkipped = n; return; } i.dir = (fs::path(folderFor(root, (Kind)k)) / rel).wstring();
        if (k == PHOTOS && x != L"gif") { pics.push_back(f); if (x == L"jfif" || x == L"jpe") made = false; if (made || i.size > BIG_PHOTO) { i.make = PICTURE; i.must = made; i.guess = std::min(i.size, 450000ull); } } else others++;
        if (k == SONGS && made) { i.make = SONG; i.must = true; i.guess = std::min(i.size, 6000000ull); } else if (k == SONGS && kindOf(i.from) == SONGS && i.size > BIG_SONG) { SongFacts t = songFacts(i.from); unsigned long long g = (unsigned long long)(t.seconds * SONG_KBPS[0] * 125); if (g && g < i.size * 8 / 10) { i.make = SONG; i.guess = g; } }
        if (k == BOOKKIND && !made && (x == L"pdf" || x == L"epub") && i.size > BIG_COMIC) { i.make = BOOK; i.guess = i.size / 2; }
        if (k == BOOKKIND && made) { i.make = COMIC; i.must = true; i.guess = i.size > BIG_COMIC ? i.size / 3 : i.size; }
        if (k == FILMS && x != L"srt") { FilmFacts t = filmFacts(f.wstring()); if (x == L"mts") made = false; bool plays = t.codec.empty() || t.codec == L"H264" || t.codec == L"H264ES" || t.codec == L"MP4V" || t.codec == L"MPEG2" || t.codec == L"MPEG1" || t.codec == L"MP2V" || t.codec == L"MPG1";      // the rest has no place in the console's video chip
            if (made || !plays || (t.known && (std::max(t.w, t.h) > 960 || std::min(t.w, t.h) > 580))) { i.make = FILM; i.must = made || !plays; if (t.seconds > 0) i.guess = std::min(i.size, (unsigned long long)(t.seconds * 210000)); } }
        if (there(i)) { p.same++; return; } p.items.push_back(i); p.count[k]++; };
    std::function<void(const fs::path &, const fs::path &, int)> folder = [&](const fs::path &d, const fs::path &rel, int level) {
        vector<fs::path> files, dirs; for (fs::directory_iterator i(d, fs::directory_options::skip_permission_denied, e), end; !e && i != end; i.increment(e)) { std::error_code q; if (i->is_symlink(q)) continue; (i->is_directory(q) ? dirs : files).push_back(i->path()); }
        std::sort(files.begin(), files.end()); std::sort(dirs.begin(), dirs.end()); bool songs = std::any_of(files.begin(), files.end(), [](auto &f) { return kindOf(f.wstring()) == SONGS; });
        for (auto &f : files) claim(f); for (auto &f : files) one(f, rel, songs); if (level < 20) for (auto &s : dirs) folder(s, level < DEEP ? rel / s.filename() : rel, level + 1); };
    wstring card = lower(root);
    for (auto &s : paths) claim(s);
    for (auto &s : paths) { if (lower(s).starts_with(card)) { p.same++; continue; }      // already on the card
        fs::path f(s); if (fs::is_directory(f, e)) folder(f, f.filename(), 1); else one(f, L"", kindOf(s) == PHOTOS && std::any_of(paths.begin(), paths.end(), [&](auto &q) { return kindOf(q) == SONGS && lower(coverOf(q)) == lower(coverOf(s)); })); }      // "Song.jpg" dropped together with "Song.mp3" is its picture
    { vector<Item *> songs; for (auto &i : p.items) if (!i.game && kindOf(i.from) == SONGS) songs.push_back(&i); p.songs = (int)songs.size(); ULONGLONG until = GetTickCount64() + 2500; std::set<wstring> bare;      // which songs have no picture? Not worth a long wait
        for (auto *i : songs) { if (GetTickCount64() > until || progress.cancel) { p.bare = -1; break; } fs::path d = fs::path(i->from).parent_path(); bool has = songHasPicture(i->from) || fs::exists(longPath(coverOf(i->from)), e); for (auto n : { L"cover.jpg", L"folder.jpg", L"cover.png", L"front.jpg", L"AlbumArt.jpg" }) has = has || (std::any_of(p.items.begin(), p.items.end(), [&](auto &q) { return q.dir == i->dir && !_wcsicmp(q.name.c_str(), n); }) || fs::exists(longPath(fs::path(i->dir) / n), e)); if (!has) { p.bare++; bare.insert(i->from); } }
        for (auto *i : songs) i->art = p.bare < 1 || bare.count(i->from); }      // those without one, or all when there are none
    if (inBooks && !others && pics.size() > 1) {      // only pictures, brought to the books: they are the pages of a comic
        std::sort(pics.begin(), pics.end(), [](auto &a, auto &b) { return StrCmpLogicalW(a.c_str(), b.c_str()) < 0; }); for (auto &f : pics) p.comic.push_back(f.wstring());
        fs::path one = paths.size() == 1 ? fs::path(paths[0]) : pics[0].parent_path(); p.comicName = one.filename().wstring(); p.items.clear(); std::fill(p.count, p.count + KINDS, 0); }
    for (auto &i : p.items) { p.full += i.must && i.make != COMIC ? i.guess : i.size; p.less += i.guess; if (!i.must && i.make == FILM) p.bigFilms++; if (!i.must && i.make == PICTURE) p.bigPictures++; if (!i.must && i.make == SONG) p.bigSongs++; if (i.make == BOOK) p.bigBooks++; if (i.make == COMIC && i.size > BIG_COMIC) p.bigComics++; }
    return p;
}
void choose(Plan &p, bool smaller) { for (auto &i : p.items) { i.fit = smaller; if (!smaller && i.make == COMIC) i.guess = i.size; else if (!smaller && !i.must) { i.make = AS_IS; i.guess = i.size; } } }
Plan planSave(const vector<wstring> &paths, const wstring &dir)
{
    Plan p; std::error_code e; for (auto &s : paths) { fs::path f(s); Item i; i.from = s; i.dir = dir; i.name = f.filename().wstring(); i.size = i.guess = fs::file_size(f, e); if (e) { e.clear(); if (!p.skipped++) p.firstSkipped = i.name; continue; } if (there(i)) { p.same++; continue; } p.full += i.size; p.items.push_back(i); } p.less = p.full; return p;
}
Plan planSaveGames(const vector<Entry> &games, const wstring &dir)      // a game of several files gets a folder, a saved state brings its picture
{
    Plan p; std::error_code e; for (auto &g : games) { vector<wstring> v = { g.path }; v.insert(v.end(), g.with.begin(), g.with.end()); for (auto &s : v) { Item i; i.from = s; i.dir = g.kind == GAME && v.size() > 1 ? (fs::path(dir) / g.name).wstring() : dir; i.name = fs::path(s).filename().wstring(); i.size = i.guess = fs::file_size(longPath(s), e); if (e) { e.clear(); p.unread++; continue; } if (there(i)) { p.same++; continue; } p.full += i.size; p.items.push_back(i); } } p.less = p.full; return p;
}
Plan planBackup(const wstring &root, const wstring &dir)      // saves, states and settings. No games, no media
{
    Plan p; p.compare = true; std::error_code e; fs::path r = fs::path(root) / L"retroarch", to(dir); auto shut = [&](const fs::path &d) { if (e && isDir(d.wstring())) p.unread++; e.clear(); };      // a folder that is not there is no fault
    auto add = [&](const fs::path &f, const fs::path &rel) { std::error_code q; auto n = fs::file_size(f, q); if (q) { if (isFile(f.wstring())) p.unread++; return; } Item i; i.from = f.wstring(); i.dir = (to / rel.parent_path()).wstring(); i.name = rel.filename().wstring(); i.size = i.guess = n; p.items.push_back(i); p.full = p.less += n; };
    std::function<void(const fs::path &)> all = [&](const fs::path &d) { vector<fs::path> dirs; for (fs::directory_iterator i(d, e), end; !e && i != end; i.increment(e)) { std::error_code q; if (i->is_symlink(q)) continue; if (i->is_directory(q)) dirs.push_back(i->path()); else add(i->path(), i->path().lexically_relative(r)); } shut(d); for (auto &s : dirs) all(s); };
    for (auto d : { L"saves", L"states", L"config" }) all(r / d);
    for (fs::directory_iterator i(r / L"menu", e), end; !e && i != end; i.increment(e)) if (extOf(i->path()) == L"txt") add(i->path(), fs::path(L"menu") / i->path().filename());
    shut(r / L"menu");
    add(r / L"retroarch.cfg", L"retroarch.cfg"); return p;
}

// ---- converting and copying, in the background
Progress progress; static unsigned long long doneBefore, copyShare, copySize;
static DWORD CALLBACK onCopy(LARGE_INTEGER, LARGE_INTEGER done, LARGE_INTEGER, LARGE_INTEGER, DWORD, DWORD, HANDLE, HANDLE, LPVOID) { progress.done = doneBefore + (unsigned long long)((double)done.QuadPart / std::max(1ull, copySize) * copyShare); if (progress.slow) Sleep(progress.slow); return progress.cancel ? PROGRESS_CANCEL : PROGRESS_CONTINUE; }
bool freeEnough(const wstring &dir, unsigned long long need, wstring &why)
{
    fs::path p(dir); std::error_code e; while (!fs::exists(p, e) && p.has_parent_path() && p != p.parent_path()) p = p.parent_path();
    ULARGE_INTEGER a; if (!GetDiskFreeSpaceExW(p.c_str(), &a, nullptr, nullptr)) { why = L"Cannot see how much room there is."; return false; }
    const unsigned long long spare = 64ull << 20;      // room for the console's own saves
    if (need + spare <= a.QuadPart) return true;
    why = L"This needs " + sizeText(need) + L", and only " + sizeText(a.QuadPart > spare ? a.QuadPart - spare : 0) + L" is free."; return false;
}
wstring workFolder() { wchar_t t[MAX_PATH]; GetTempPathW(MAX_PATH, t); return wstring(t) + L"SF3001\\work-" + std::to_wstring(GetCurrentProcessId()); }
static bool sameBytes(const wstring &a, const wstring &b)
{
    std::ifstream x(fs::path(a), std::ios::binary), y(fs::path(b), std::ios::binary); if (!x || !y) return false; vector<char> p(1 << 18), q(1 << 18);
    for (;;) { x.read(p.data(), p.size()); y.read(q.data(), q.size()); if (x.gcount() != y.gcount() || x.bad() || y.bad() || memcmp(p.data(), q.data(), (size_t)x.gcount())) return false; if (!x.gcount() || (x.eof() && y.eof())) return true; }
}
static DWORD copyOne(const wstring &from, const wstring &dir, const wstring &stem, const wstring &ext, const wstring &root, int level, wstring &why, wstring *made = nullptr)      // under another name until it is complete, so a half copied file never shows up in the console
{
    std::error_code e; fs::create_directories(longPath(dir), e); fs::path to; for (int n = 1; ; n++) { /* also taken: a name like THESIM~1.SAV that is Windows' short one for another file */ to = longPath(fs::path(dir) / (stem + (n == 1 ? L"" : L" (" + std::to_wstring(n) + L")") + ext)); if (!fs::exists(to, e)) break; }
    wstring part = to.wstring() + L".part"; DWORD err = 0; copySize = fs::file_size(from, e); if (e) return ERROR_FILE_NOT_FOUND;
    if (!CopyFileExW(from.c_str(), part.c_str(), onCopy, nullptr, nullptr, COPY_FILE_FAIL_IF_EXISTS)) err = GetLastError(); else if (fs::file_size(part, e) != copySize || e) err = ERROR_WRITE_FAULT;
    else { DWORD a = GetFileAttributesW(part.c_str()); if (a != INVALID_FILE_ATTRIBUTES && a & (FILE_ATTRIBUTE_READONLY | FILE_ATTRIBUTE_HIDDEN)) SetFileAttributesW(part.c_str(), FILE_ATTRIBUTE_NORMAL);
        if (level >= 0 && !(why = writeMarks(root, { { (fs::path(dir) / to.filename()).wstring(), level } }, false)).empty()) err = ERROR_CANCELLED;      // marked before it has its name: never on the card without
        else if (!MoveFileExW(part.c_str(), to.c_str(), MOVEFILE_WRITE_THROUGH)) err = GetLastError(); }      // fails rather than replace
    if (err && err != ERROR_FILE_EXISTS) DeleteFileW(part.c_str()); if (made) *made = to.wstring(); return err;
}
bool startJob(Plan plan, wstring say)
{
    if (progress.busy.exchange(true)) return false;
    unsigned long long total = 0; for (auto &i : plan.items) total += std::max(i.size, 1ull); progress.cancel = false; progress.done = 0; progress.total = total; progress.say(L"Starting");
    std::thread([plan = std::move(plan), say = std::move(say)]() mutable {
        SetThreadExecutionState(ES_CONTINUOUS | ES_SYSTEM_REQUIRED); CoInitializeEx(nullptr, COINIT_MULTITHREADED); int ok = 0, bad = 0, n = 0, asWas = 0, other = 0, extra = 0; vector<std::pair<wstring, wstring>> copies; std::map<int, vector<wstring>> listed; wstring otherName, why, note, work = workFolder(); doneBefore = 0; std::error_code e;
        auto place = [&](const Item &g, unsigned long long share, wstring &err) {      // all files of a game, or none of them
            vector<wstring> v = { g.from }, made; v.insert(v.end(), g.with.begin(), g.with.end()); unsigned long long all = 0; for (auto &f : v) all += std::max<unsigned long long>(1, fs::file_size(longPath(f), e));
            for (auto &f : v) { wstring s, x, none, to; split(v.size() > 1 || g.name.empty() ? fs::path(f).filename().wstring() : g.name, s, x); copyShare = (unsigned long long)((double)share * std::max<unsigned long long>(1, fs::file_size(longPath(f), e)) / all); progress.say(L"Copying   " + s + x); DWORD c = copyOne(longPath(f).wstring(), g.dir, s, x, plan.root, -1, none, &to); if (c) { err = errorText(c); for (auto &m : made) DeleteFileW(m.c_str()); if (!g.with.empty()) RemoveDirectoryW(longPath(g.dir).c_str()); return c; } made.push_back(to); doneBefore += copyShare; progress.done = doneBefore; }
            for (int s = 0; s < SYSTEMS; s++) if (g.with.empty() && !_wcsicmp(g.dir.c_str(), (plan.root + systems[s].folder).c_str()) && inOriginal(s, made[0])) listed[s].push_back(fs::path(made[0]).filename().wstring());
            return (DWORD)0; };
        for (auto &i : plan.items) {
            if (progress.cancel) break;
            if (i.game) {
                unsigned long long at = doneBefore, size = std::max(i.size, 1ull); wstring err; DWORD c = 0; int put = 0;
                if (i.make != UNPACK) { c = place(i, size, err); put = !c; }
                else { wstring box = work + L"\\game"; fs::remove_all(box, e); progress.say(L"Unpacking   " + i.name, L" "); err = unpack(i.from, box);
                    if (err.empty()) { Plan q = planUpload(plan.root, { box }, GAMES, i.hint); unsigned long long all = 1; for (auto &g : q.items) all += g.make == UNPACK ? 0 : g.size; for (auto &g : q.items) if (!progress.cancel && g.make != UNPACK) { if ((c = place(g, (unsigned long long)((double)size * g.size / all), err))) break; put++; } if (!put && !c) { if (q.same) { plan.same++; put = -1; } else err = q.skipped && !q.whySkipped.empty() ? q.firstSkipped + L" " + q.whySkipped : L"there is no game in it for this console"; } } fs::remove_all(box, e); }
                if (progress.cancel) break; if (put > 0) ok += put; else if (!put && !bad++) why = err; if (put < 1 || put > 1) extra += put < 0 ? -1 : put > 1 ? put - 1 : 0; doneBefore = at + size; progress.done = doneBefore; if (c == ERROR_DISK_FULL || c == ERROR_NOT_READY || c == ERROR_WRITE_PROTECT) break; n++; continue; }
            n++; wstring count = plan.items.size() > 1 ? L" " + std::to_wstring(n) + L" of " + std::to_wstring(plan.items.size()) : L"", stem, ext, from = i.from, err; split(i.name, stem, ext); unsigned long long size = std::max(i.size, 1ull); wstring last = newExt({ .make = AS_IS }, ext); copyShare = size;
            if (i.make != AS_IS) {
                fs::create_directories(work, e); wstring made = work + L"\\made" + newExt(i, ext); DeleteFileW(made.c_str()); const wchar_t *verb = i.pool || i.tube ? L"Downloading" : i.make == COMIC ? L"Making a comic" : L"Converting"; progress.say(verb + count + L"   " + stem, i.pool ? L"" : L"0%"); double top = .9;
                Part part = [&](double d) { progress.done = doneBefore + (unsigned long long)(std::clamp(d, 0., 1.) * top * size); if (!i.pool) progress.say(verb + count + L"   " + stem, std::to_wstring((int)(d * 100)) + L"%"); if (progress.slow) Sleep(progress.slow); };
                if (i.pool) err = makePool(*i.pool, made, i.fit ? 1280 : 0, part, note); else if (i.tube) err = makeTube(*i.tube, i.make == SONG, made, !i.art, part);
                else if (i.make == PICTURE) err = makePicture(i.from, made, i.fit || i.must ? PHOTO_SIDE : 0); else if (i.make == SONG) err = makeSong(i.from, made, part, i.must ? 0 : SONG_KBPS[0]); else if (i.make == BOOK) err = shrinkBook(i.from, made, false, part); else if (i.make == FILM) err = makeFilm(i.from, made, part);
                else { vector<wstring> pages = i.pages; wstring box = work + L"\\pages"; if (pages.empty()) { fs::remove_all(box, e); err = unpack(i.from, box); if (err.empty()) for (fs::recursive_directory_iterator w(box, e), end; !e && w != end; w.increment(e)) { std::error_code q; if (w->is_regular_file(q) && !w->is_symlink(q) && kindOf(w->path().wstring()) == PHOTOS && w->path().filename().wstring()[0] != L'.' && w->path().wstring().find(L"__MACOSX") == wstring::npos) pages.push_back(w->path().wstring()); } std::sort(pages.begin(), pages.end(), [](auto &a, auto &b) { return StrCmpLogicalW(a.c_str(), b.c_str()) < 0; }); if (err.empty() && pages.empty()) err = L"there are no pictures in it"; } if (err.empty()) err = makeComic(pages, stem, made, i.fit ? 1280 : 0, part); fs::remove_all(box, e); }
                if (progress.cancel) { DeleteFileW(made.c_str()); break; }
                e.clear(); if (err.empty() && !i.from.empty()) { auto t = fs::last_write_time(i.from, e); if (!e) fs::last_write_time(made, t, e); }      // keeps its date, for the album's order and to know it again
                bool original = kindOf(i.from) >= 0 && i.make != COMIC && [&] { bool m; kindOf(i.from, &m); return !m; }();      // one the console may open as it is
                if (err.empty() && original && !i.must && fs::file_size(made, e) >= i.size) { }                                // no gain: keep the original
                else if (err.empty()) { from = made; last = newExt(i, ext); copyShare = size / 10; doneBefore += size - copyShare; }
                else if (original) { asWas++; err.clear(); }                                                                  // could not be converted: better as it is than not at all
                else { if (!bad++) why = err; doneBefore += size; progress.done = doneBefore; continue; }
            }
            progress.say(L"Copying" + count + L"   " + stem + last); wstring mark, to; DWORD c = copyOne(from, i.dir, stem, last, plan.root, plan.level, mark, &to); if (from != i.from) DeleteFileW(from.c_str());
            if (c) { if (progress.cancel) break; if (!bad++) why = mark.empty() ? errorText(c) : mark; if (c == ERROR_DISK_FULL || c == ERROR_NOT_READY || c == ERROR_WRITE_PROTECT) break; } else { ok++; if (i.make == SONG && !i.from.empty() && from != i.from && (plan.cover.empty() || !i.art) && !fs::exists(longPath(coverOf(to)), e)) if (auto j = songPicture(i.from); !j.empty()) swapIn(longPath(coverOf(to)).wstring(), std::string(j.begin(), j.end()));      // converting leaves the picture inside behind
                if (i.art && !plan.cover.empty()) if (wstring w = swapIn(longPath(coverOf(to)).wstring(), std::string(plan.cover.begin(), plan.cover.end())); !w.empty()) note = L"A picture was not saved: " + w + L"."; if (plan.compare) { copies.push_back({ from, to }); if (wstring f = fs::path(to).filename().wstring(); f != stem + last && !other++) otherName = f; } }
            doneBefore += copyShare; progress.done = doneBefore;
        }
        for (size_t k = 0; k < copies.size() && !progress.cancel; k++) { progress.say(L"Checking the copies", std::to_wstring(k * 100 / copies.size()) + L"%"); if (sameBytes(copies[k].first, copies[k].second)) continue; ok--; if (!bad++) why = L"the copy of " + fs::path(copies[k].first).filename().wstring() + L" is not the same"; }      // at the end, so that one copy spoiling another is seen as well
        wstring unlisted; for (auto &[s, v] : listed) if (wstring w = originalList(plan.root, s, v, {}); !w.empty()) unlisted = w;
        fs::remove_all(work, e); wchar_t t[400]; swprintf(t, 400, say.c_str(), ok, ok == 1 ? L"" : L"s"); wstring r = t; int missed = (int)plan.items.size() + extra - ok; bool single = plan.items.size() == 1;
        if (progress.cancel) r = ok || !single ? L"Stopped. " + r : L"Stopped."; else if (missed && single) r = L"Not added: " + why + (why.ends_with(L".") ? L"" : L"."); else if (missed) r += L" " + std::to_wstring(missed) + L" failed: " + why + (why.ends_with(L".") ? L"" : L"."); else if (!note.empty()) r += L" " + note;
        if (!unlisted.empty()) r += L" The Original menu's list was not changed: " + unlisted + L".";
        if (asWas) r += L" " + std::to_wstring(asWas) + L" could not be converted and " + (asWas == 1 ? L"was" : L"were") + L" copied as " + (asWas == 1 ? L"it was." : L"they were.");
        if (other) r += L" " + std::to_wstring(other) + L" got another name: " + otherName + (other > 1 ? L", ..." : L"") + L".";
        if (plan.unread) r += L" " + std::to_wstring(plan.unread) + L" could not be read.";
        if (plan.same) r += L" " + std::to_wstring(plan.same) + L" already there.";
        if (plan.skipped) r += L" " + std::to_wstring(plan.skipped) + L" skipped" + (plan.whySkipped.empty() ? L", the console cannot open " + wstring(plan.skipped == 1 ? L"it" : L"them") + L" (" + plan.firstSkipped + (plan.skipped > 1 ? L", ...)." : L").") : L": " + plan.firstSkipped + L" " + plan.whySkipped + L".");
        CoUninitialize(); SetThreadExecutionState(ES_CONTINUOUS); { std::lock_guard g(progress.lock); progress.result = r; progress.bad = (!progress.cancel && missed) || plan.skipped || plan.unread || asWas || !unlisted.empty(); progress.finished = true; } progress.busy = false;
    }).detach(); return true;
}
// ---- making smaller what is on the card already
Slim lookSlim(vector<Entry> list)
{
    Slim s; ULONGLONG until = GetTickCount64() + 6000; for (auto &e : list) {
        unsigned long long g[2] = { e.size, e.size }; if (e.kind == BOOKKIND || GetTickCount64() > until) s.known = false;
        else if (e.kind == SONGS) { double t = songFacts(e.path).seconds; if (t > 0) for (int i = 0; i < 2; i++) g[i] = std::min(e.size, (unsigned long long)(t * SONG_KBPS[i] * 125)); else s.known = false; }
        else { FilmFacts f = filmFacts(e.path); int w, h; double fps; unsigned v, a; if (f.seconds > 0) for (int i = 0; i < 2; i++) { filmSize(f, i, w, h, fps, v, a); g[i] = std::min(e.size, (unsigned long long)(f.seconds * (v + a) / 8 * 1.02)); } else s.known = false; }
        for (auto &x : g) if (x > e.size * 9 / 10) x = e.size; s.now += e.size; s.less += g[0]; s.least += g[1]; } s.list = std::move(list); return s;
}
template <class F> static bool patient(F f)      // Windows lets go of a film or song a moment after converting it
{
    for (int i = 0; ; i++) { if (f()) return true; DWORD e = GetLastError(); if ((e != ERROR_SHARING_VIOLATION && e != ERROR_ACCESS_DENIED && e != ERROR_USER_MAPPED_FILE) || i > 40 || progress.cancel) { SetLastError(e); return false; } Sleep(200); }
}
static wstring putBack(const wstring &root, const Entry &e, const wstring &made, const wstring &ext, wstring &now)      // the smaller file takes the place of the large one, and only when it is there for certain
{
    fs::path was = longPath(e.path), to = was; if (ext != was.extension().wstring() && _wcsicmp(ext.c_str(), was.extension().c_str())) to.replace_extension(ext); bool other = to != was; std::error_code q; if (other && fs::exists(to, q)) return L"there is already a file called " + to.filename().wstring();
    wstring part = to.wstring() + L".part"; auto stop = [&](DWORD err) { SetFileAttributesW(part.c_str(), FILE_ATTRIBUTE_NORMAL); DeleteFileW(part.c_str()); return progress.cancel ? wstring(L"stopped") : errorText(err); }; copyShare = 0; copySize = 1; DeleteFileW(part.c_str());
    if (!CopyFileExW(made.c_str(), part.c_str(), onCopy, nullptr, nullptr, COPY_FILE_FAIL_IF_EXISTS)) return stop(GetLastError()); SetFileAttributesW(part.c_str(), FILE_ATTRIBUTE_NORMAL); HANDLE h = CreateFileW(part.c_str(), GENERIC_READ | GENERIC_WRITE, 0, nullptr, OPEN_EXISTING, 0, nullptr); if (h == INVALID_HANDLE_VALUE) return stop(GetLastError());
    FILETIME t = { (DWORD)e.time, (DWORD)(e.time >> 32) }; SetFileTime(h, nullptr, nullptr, &t); bool good = FlushFileBuffers(h); DWORD err = GetLastError(); CloseHandle(h); if (!good) return stop(err); if (!sameBytes(made, part)) return stop(ERROR_WRITE_FAULT); if (progress.cancel) return stop(0);
    wstring full = fs::path(e.path).replace_extension(to.extension()).wstring(); if (other && (e.level > 0 || e.level != e.own)) if (wstring why = writeMarks(root, { { full, e.level } }, false); !why.empty()) { stop(0); return why; }      // it stays for the same people
    SetFileAttributesW(was.c_str(), FILE_ATTRIBUTE_NORMAL); if (!patient([&] { return MoveFileExW(part.c_str(), to.c_str(), MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH); })) { err = GetLastError(); if (other) writeMarks(root, { { full, -1 } }, false); return stop(err); }
    if (other) { if (!patient([&] { return DeleteFileW(was.c_str()); })) { err = GetLastError(); DeleteFileW(to.c_str()); writeMarks(root, { { full, -1 } }, false); return errorText(err); } writeMarks(root, { { e.path, -1 } }, false); } now = full; return L"";
}
static void slimAll(const wstring root, DWORD serial, const vector<Entry> list, bool least)
{
    SetThreadExecutionState(ES_CONTINUOUS | ES_SYSTEM_REQUIRED); CoInitializeEx(nullptr, COINIT_MULTITHREADED); wstring work = workFolder(), why, bad; unsigned long long before = 0, after = 0, start = 0; int ok = 0, same = 0, failed = 0, n = 0; std::error_code q;
    for (auto &e : list) {
        if (progress.cancel) break; n++; wstring stem = L"Making smaller" + (list.size() > 1 ? L" " + std::to_wstring(n) + L" of " + std::to_wstring(list.size()) : L"") + L"   " + e.name, ext = e.kind == SONGS ? L".mp3" : e.kind == FILMS ? L".mp4" : fs::path(e.path).extension().wstring(), made = work + L"\\made" + ext, now; fs::create_directories(work, q); DeleteFileW(made.c_str()); progress.say(stem, L"0%");
        Part part = [&](double d) { progress.done = start + (unsigned long long)(std::clamp(d, 0., 1.) * .95 * e.size); progress.say(stem, std::to_wstring((int)(d * 100)) + L"%"); if (progress.slow) Sleep(progress.slow); }; auto skip = [&](bool fine) { start += e.size; progress.done = start; if (fine) same++; else if (!failed++) bad = why; }; auto close = [](double a, double b) { return a > 0 && fabs(a - b) < std::max(1.5, a * .01); };
        if (!(why = cardIsOurs(root, serial)).empty()) { failed += (int)list.size() - n + 1; bad = why; break; } wstring src = longPath(e.path).wstring().size() == e.path.size() ? e.path : L""; if (src.empty()) { why = L"its name is too long"; skip(false); continue; }
        if (e.kind == SONGS) { SongFacts f = songFacts(src); if (f.seconds > 0 && e.size * .9 <= f.seconds * SONG_KBPS[least] * 125) { skip(true); continue; } why = makeSong(src, made, part, SONG_KBPS[least]); if (why.empty() && !close(f.seconds, songFacts(made).seconds)) why = L"the smaller one was not right"; }
        else if (e.kind == FILMS) { FilmFacts f = filmFacts(src); int w, h; double fps; unsigned v, a; filmSize(f, least, w, h, fps, v, a); if (f.seconds > 0 && e.size * .9 <= f.seconds * (v + a) / 8) { skip(true); continue; } why = makeFilm(src, made, part, least); if (why.empty()) if (FilmFacts g = filmFacts(made); !close(f.seconds, g.seconds) || !g.w) why = L"the smaller one was not right"; }
        else why = shrinkBook(src, made, least, part);
        if (progress.cancel) break; if (!why.empty()) { skip(false); continue; } unsigned long long size = fs::file_size(made, q); if (q || size > e.size * .9) { q.clear(); skip(true); continue; }
        vector<BYTE> art; if (e.kind == SONGS && e.with.empty()) art = songPicture(src); progress.say(stem, L"Copying to the card"); doneBefore = start + e.size * 19 / 20; why = putBack(root, e, made, ext, now); if (progress.cancel && !why.empty()) break; if (!why.empty()) { skip(false); continue; }
        if (!art.empty() && !fs::exists(coverOf(now), q)) swapIn(coverOf(now), std::string(art.begin(), art.end())); ok++; before += e.size; after += size; start += e.size; progress.done = start; }      // its picture was inside the old file
    fs::remove_all(work, q); const wchar_t *what = list[0].kind == SONGS ? L"song" : list[0].kind == FILMS ? L"film" : L"book"; bool one = list.size() == 1; auto many = [&](int k) { return std::to_wstring(k) + L" " + what + (k == 1 ? L"" : L"s"); };
    wstring r = ok ? (one ? wstring(L"Made smaller: ") : many(ok) + L" made smaller: ") + sizeText(before) + L" became " + sizeText(after) + L"." : L""; if (progress.cancel) r = L"Stopped." + (r.empty() ? L"" : L" " + r); if (same) r += (r.empty() ? L"" : L" ") + (one ? L"This " + wstring(what) + L" is small already." : same == (int)list.size() ? L"These are small already." : std::to_wstring(same) + (same == 1 ? L" was small already." : L" were small already.")); if (failed) r += (r.empty() ? L"" : L" ") + (one ? L"Not made smaller: " : std::to_wstring(failed) + L" stayed as " + (failed == 1 ? L"it was: " : L"they were: ")) + bad + L".";
    CoUninitialize(); SetThreadExecutionState(ES_CONTINUOUS); { std::lock_guard g(progress.lock); progress.result = r; progress.bad = failed > 0; progress.finished = true; } progress.busy = false;
}
bool makeSlim(const wstring &root, DWORD serial, vector<Entry> list, bool least)
{
    if (progress.busy.exchange(true)) return false; unsigned long long total = 0; for (auto &e : list) total += std::max(e.size, 1ull); progress.cancel = false; progress.done = 0; progress.total = total; progress.say(L"Starting", L" ");
    std::thread(slimAll, root, serial, std::move(list), least).detach(); return true;
}
wstring coverOf(const wstring &song) { size_t d = song.rfind(L'.'), s = song.find_last_of(L"\\/"); return (d == wstring::npos || (s != wstring::npos && d < s) ? song : song.substr(0, d)) + L".jpg"; }
bool coverShared(const wstring &song)
{
    wstring c = coverOf(song), stem = lower(fs::path(song).stem().wstring()); WIN32_FIND_DATAW d; HANDLE h = FindFirstFileW((longPath(c).wstring().substr(0, longPath(c).wstring().size() - 3) + L"*").c_str(), &d); if (h == INVALID_HANDLE_VALUE) return false; bool other = false;
    do { fs::path f(d.cFileName); other = other || (kindOf(d.cFileName) == SONGS && lower(f.stem().wstring()) == stem && _wcsicmp(f.c_str(), fs::path(song).filename().c_str())); } while (FindNextFileW(h, &d)); FindClose(h); return other;
}
bool setCovers(const wstring &root, DWORD serial, vector<wstring> songs, vector<BYTE> jpeg)
{
    if (progress.busy.exchange(true)) return false; progress.cancel = false; progress.done = 0; progress.total = songs.size(); progress.say(L"Setting the picture", L" ");
    std::thread([=] {
        wstring why = cardIsOurs(root, serial); size_t ok = 0; const std::string s(jpeg.begin(), jpeg.end()); if (why.empty()) for (auto &f : songs) { if (progress.cancel) break; if (GetFileAttributesW(longPath(f).c_str()) == INVALID_FILE_ATTRIBUTES) { why = L"the song is gone"; continue; } if (wstring w = swapIn(longPath(coverOf(f)).wstring(), s); w.empty()) ok++; else why = w; progress.done++; if (progress.slow) Sleep(progress.slow); }
        wstring r = !ok && !why.empty() ? L"Picture not set: " + why + L"." : songs.size() == 1 ? L"Picture set." : (progress.cancel ? L"Stopped. " : L"") + (L"Picture set for " + std::to_wstring(ok)) + (ok == 1 ? L" song." : L" songs.") + (why.empty() ? L"" : L" The others failed: " + why + L".");
        { std::lock_guard g(progress.lock); progress.result = r; progress.bad = !why.empty(); progress.finished = true; } progress.busy = false;
    }).detach(); return true;
}
wstring renameEntry(const wstring &root, const Entry &e, const wstring &name)
{
    wstring n = name; while (!n.empty() && (n.back() == L' ' || n.back() == L'.')) n.pop_back(); while (!n.empty() && (n[0] == L' ' || n[0] == L'.')) n.erase(0, 1);
    if (n.empty()) return L"Type a name first."; if (n.find_first_of(L"<>:\"/\\|?*") != wstring::npos) return L"A name cannot contain  < > : \" / \\ | ? *"; if (n.size() > 150) return L"That name is too long.";
    fs::path from(e.path), to = from.parent_path() / (n + from.extension().wstring()); if (to == from) return L"";
    std::error_code q; if (fs::exists(to, q) && lower(to.wstring()) != lower(from.wstring())) return L"There is already a file with that name.";
    bool art = e.kind == SONGS && !e.with.empty() && lower(from.stem().wstring()) != lower(to.stem().wstring()); wstring pic = art ? coverOf(to.wstring()) : L""; if (art && fs::exists(pic, q)) return L"There is already a picture with that name.";
    bool marked = e.level > 0 || e.level != e.own; if (marked) if (wstring why = writeMarks(root, { { to.wstring(), e.level } }, false); !why.empty()) return L"Not renamed: " + why + L".";      // it stays for the same people, also when "18+" goes from its name
    if (!MoveFileExW(from.c_str(), to.c_str(), 0)) { DWORD err = GetLastError(); if (marked) writeMarks(root, { { to.wstring(), -1 }, { from.wstring(), e.level } }, false); return L"Not renamed: " + errorText(err) + L"."; } if (lower(from.wstring()) != lower(to.wstring())) writeMarks(root, { { from.wstring(), -1 } }, false);
    if (art) { if (coverShared(from.wstring())) CopyFileW(e.with[0].c_str(), pic.c_str(), TRUE); else MoveFileExW(e.with[0].c_str(), pic.c_str(), 0); } return L"";      // its picture goes along
}
wstring cardIsOurs(const wstring &root, DWORD serial)
{
    if (root.size() != 3 ? !folderCards : GetDriveTypeW(root.c_str()) != DRIVE_REMOVABLE) return L"this is not a removable card"; if (cardSerial(root) != serial) return L"another card was put in"; if (!ourMenu(root)) return L"this card does not have our menu"; return L"";
}
wstring setConsoleClock(const wstring &root, DWORD serial)      // the console has no clock of its own: it goes on from this
{
    if (wstring why = cardIsOurs(root, serial); !why.empty()) return why;
    wstring f = root + L"retroarch\\menu\\clock.txt", n = root + L"retroarch\\menu\\clock.new"; char had[64] = {}, now[64]; DWORD got = 0; long long sec = 0; int exact = 0, used = 0; SYSTEMTIME s; FILETIME t;
    HANDLE h = CreateFileW(f.c_str(), GENERIC_READ | GENERIC_WRITE, FILE_SHARE_READ, nullptr, OPEN_EXISTING, FILE_FLAG_WRITE_THROUGH, nullptr); DWORD e = h == INVALID_HANDLE_VALUE ? GetLastError() : 0; if (e && e != ERROR_FILE_NOT_FOUND) return errorText(e);
    if (!e && (!ReadFile(h, had, 63, &got, nullptr) || (got && (sscanf_s(had, "%lld %d%n", &sec, &exact, &used) != 2 || sec < 0 || (exact & ~1) || strspn(had + used, "\r\n") + used != got)))) { CloseHandle(h); return L"clock.txt on it is not the menu's"; }
    GetLocalTime(&s); SystemTimeToFileTime(&s, &t); int len = snprintf(now, 64, "%lld 0\n", (((long long)t.dwHighDateTime << 32 | t.dwLowDateTime) - 116444736000000000LL) / 10000000); DWORD w = 0; bool ok;
    if (!e && got == (DWORD)len) {      // the usual case: the same 13 bytes again, in their own place. The card's list of free space is not touched, and there is never half a file
        FILETIME keep = { 0xffffffff, 0xffffffff }; SetFileTime(h, nullptr, &keep, &keep); SetFilePointer(h, 0, nullptr, FILE_BEGIN); ok = WriteFile(h, now, len, &w, nullptr) && w == (DWORD)len; e = ok ? 0 : GetLastError(); CloseHandle(h); return ok ? L"" : errorText(e); }
    if (!e) CloseHandle(h); h = CreateFileW(n.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS, FILE_FLAG_WRITE_THROUGH, nullptr); if (h == INVALID_HANDLE_VALUE) return errorText(GetLastError()); ok = WriteFile(h, now, len, &w, nullptr) && w == (DWORD)len; e = ok ? 0 : GetLastError(); CloseHandle(h);
    if (ok && !MoveFileExW(n.c_str(), f.c_str(), MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH)) { ok = false; e = GetLastError(); } if (!ok) DeleteFileW(n.c_str()); return ok ? L"" : errorText(e);
}
static wstring ageText(const std::string &menu, const wstring &root)      // menu/parental.txt, chosen on the console (port/front/age.h). No file: adult
{
    if (menu.find("parental.txt") == std::string::npos) return L""; std::ifstream f(fs::path(root) / L"retroarch\\menu\\parental.txt"); std::string w; if (!f) return L"Adult"; f >> w; return w == "unlocked" ? L"Unlocked" : w == "teen" ? L"Teen" : w == "adult" ? L"Adult" : L"Child";
}
bool lockKnown(const wstring &root) { return menuFile(root).find("/tmp/lock_open") != std::string::npos; }
wstring setLock(const wstring &root, DWORD serial, const wstring &pin)      // menu/lock.txt, read by the console's port/front/lock.h: "1 ROUNDS SALT HASH"
{
    if (wstring why = cardIsOurs(root, serial); !why.empty()) return why;
    wstring f = root + L"retroarch\\menu\\lock.txt"; if (pin.empty()) return DeleteFileW(f.c_str()) || GetLastError() == ERROR_FILE_NOT_FOUND ? L"" : errorText(GetLastError());
    if (pin.size() != 4 || pin.find_first_not_of(L"0123456789") != wstring::npos) return L"it has to be four digits"; if (!lockKnown(root)) return L"the console's menu is too old for it";
    const int rounds = 4000; BYTE b[52], h[32]; if (BCryptGenRandom(nullptr, b + 32, 16, BCRYPT_USE_SYSTEM_PREFERRED_RNG)) return L"Windows gave no random numbers"; for (int i = 0; i < 4; i++) b[48 + i] = (BYTE)pin[i];
    if (BCryptHash(BCRYPT_SHA256_ALG_HANDLE, nullptr, 0, b + 32, 20, h, 32)) return L"Windows could not work it out"; for (int i = 0; i < rounds; i++) { memcpy(b, h, 32); if (BCryptHash(BCRYPT_SHA256_ALG_HANDLE, nullptr, 0, b, 52, h, 32)) return L"Windows could not work it out"; }
    std::string s = "1 " + std::to_string(rounds) + " "; char x[3]; for (int i = 32; i < 48; i++) snprintf(x, 3, "%02x", b[i]), s += x; s += " "; for (BYTE v : h) snprintf(x, 3, "%02x", v), s += x; s += "\n"; SecureZeroMemory(b, sizeof b);
    return swapIn(f, s);
}
bool ejectCard(const wstring &root, wstring &why)      // the same steps as Eject in Explorer. Without the lock nothing is touched
{
    if (GetDriveTypeW(root.c_str()) != DRIVE_REMOVABLE) { why = L"This is not a removable card."; return false; }
    HANDLE h = CreateFileW((L"\\\\.\\" + root.substr(0, 2)).c_str(), GENERIC_READ | GENERIC_WRITE, FILE_SHARE_READ | FILE_SHARE_WRITE, nullptr, OPEN_EXISTING, 0, nullptr); DWORD n; bool ok = false;
    if (h == INVALID_HANDLE_VALUE) { why = errorText(GetLastError()); return false; }
    FlushFileBuffers(h); for (int i = 0; i < 24 && !(ok = DeviceIoControl(h, FSCTL_LOCK_VOLUME, nullptr, 0, nullptr, 0, &n, nullptr)); i++) Sleep(250);
    if (!ok) { why = L"Another program is still using the card. Close it, then try again."; CloseHandle(h); return false; }
    PREVENT_MEDIA_REMOVAL no = { FALSE }; ok = DeviceIoControl(h, FSCTL_DISMOUNT_VOLUME, nullptr, 0, nullptr, 0, &n, nullptr);
    if (ok) { DeviceIoControl(h, IOCTL_STORAGE_MEDIA_REMOVAL, &no, sizeof no, nullptr, 0, &n, nullptr); DeviceIoControl(h, IOCTL_STORAGE_EJECT_MEDIA, nullptr, 0, nullptr, 0, &n, nullptr); } else why = errorText(GetLastError());
    CloseHandle(h); return ok;
}
