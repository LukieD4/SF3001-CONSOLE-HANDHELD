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

const KindInfo kindInfo[KINDS] = {
    { L"Screenshots", { L"retroarch\\screenshots" }, L"png jpg jpeg bmp", ALBUM },
    { L"Photos",      { L"Photos", L"Photo", L"Pictures" }, L"jpg jpeg png bmp gif", ALBUM },
    { L"Recordings",  { L"retroarch\\recordings" }, L"avi", ALBUM },
    { L"Music",       { L"Music" }, L"mp3 flac ogg wav m4a aac", MUSIC },
    { L"Movies",      { L"Movies", L"Movie", L"Videos", L"Video" }, L"mp4 mkv avi mov m4v ts mpg mpeg webm flv 3gp vob m2ts", MOVIES },
    { L"Books",       { L"Books", L"Book", L"Ebooks", L"Ebook" }, L"epub pdf txt html htm fb2 md", BOOKS } };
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

static wstring swapIn(const wstring &f, const std::string &s)      // the whole new file or the old one, never half of one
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
    CardInfo c; c.root = root; auto menu = menuFile(root); c.flags = menu.find("flags.txt") != std::string::npos; c.lock = isFile(root + L"retroarch\\menu\\lock.txt"); c.age = ageText(menu, root); ULARGE_INTEGER a, t; if (GetDiskFreeSpaceExW(root.c_str(), &a, &t, nullptr)) { c.free = a.QuadPart; c.total = t.QuadPart; }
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
    WIN32_FIND_DATAW d; HANDLE h = FindFirstFileExW((dir + L"\\*").c_str(), FindExInfoBasic, &d, FindExSearchNameMatch, nullptr, FIND_FIRST_EX_LARGE_FETCH); if (h == INVALID_HANDLE_VALUE) return;
    do {
        wstring n = d.cFileName; if (n[0] == L'.') continue;
        if (d.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) { if (deep && !(d.dwFileAttributes & FILE_ATTRIBUTE_REPARSE_POINT)) look(out, dir + L"\\" + n, folder.empty() ? n : folder + L" / " + n, k, deep - 1); continue; }
        wstring e = extOf(n); if (!inList(e, kindInfo[k].ext)) continue;
        out.push_back({ dir + L"\\" + n, n.substr(0, n.size() - e.size() - 1), folder, e, k, (unsigned long long)d.nFileSizeHigh << 32 | d.nFileSizeLow, (long long)d.ftLastWriteTime.dwHighDateTime << 32 | d.ftLastWriteTime.dwLowDateTime });
    } while (FindNextFileW(h, &d)); FindClose(h);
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
    return all;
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
static const int PHOTO_SIDE = 1920; static const unsigned long long BIG_PHOTO = 2500000, BIG_COMIC = 30000000;
Plan planUpload(const wstring &root, const vector<wstring> &paths, bool inBooks)
{
    Plan p; std::error_code e; vector<fs::path> pics; int others = 0;
    auto one = [&](const fs::path &f, const fs::path &rel, bool songs) {
        if (progress.cancel) return; bool made; int k = kindOf(f.wstring(), &made); wstring x = extOf(f), n = f.filename().wstring();
        if (n[0] == L'.' || x == L"ini" || x == L"db" || x == L"lnk") return;      // Windows' own odds and ends
        if (songs && k == PHOTOS) k = SONGS;                  // a cover next to its songs stays with them
        if (x == L"srt") k = FILMS;                           // subtitles go beside their film
        if (k < 0) { if (!p.skipped++) p.firstSkipped = n; return; }
        Item i; i.from = f.wstring(); i.name = n; i.size = i.guess = fs::file_size(f, e); if (e) { e.clear(); if (!p.skipped++) p.firstSkipped = n; return; } i.dir = (fs::path(folderFor(root, (Kind)k)) / rel).wstring();
        if (k == PHOTOS && x != L"gif") { pics.push_back(f); if (x == L"jfif" || x == L"jpe") made = false; if (made || i.size > BIG_PHOTO) { i.make = PICTURE; i.must = made; i.guess = std::min(i.size, 450000ull); } } else others++;
        if (k == SONGS && made) { i.make = SONG; i.must = true; i.guess = std::min(i.size, 6000000ull); }
        if (k == BOOKKIND && made) { i.make = COMIC; i.must = true; i.guess = i.size > BIG_COMIC ? i.size / 3 : i.size; }
        if (k == FILMS && x != L"srt") { FilmFacts t = filmFacts(f.wstring()); if (x == L"mts") made = false; bool plays = t.codec.empty() || t.codec == L"H264" || t.codec == L"H264ES" || t.codec == L"MP4V" || t.codec == L"MPEG2" || t.codec == L"MPEG1" || t.codec == L"MP2V" || t.codec == L"MPG1";      // the rest has no place in the console's video chip
            if (made || !plays || (t.known && (std::max(t.w, t.h) > 960 || std::min(t.w, t.h) > 580))) { i.make = FILM; i.must = made || !plays; if (t.seconds > 0) i.guess = std::min(i.size, (unsigned long long)(t.seconds * 210000)); } }
        if (there(i)) { p.same++; return; } p.items.push_back(i); p.count[k]++; };
    std::function<void(const fs::path &, const fs::path &, int)> folder = [&](const fs::path &d, const fs::path &rel, int level) {
        vector<fs::path> files, dirs; for (fs::directory_iterator i(d, fs::directory_options::skip_permission_denied, e), end; !e && i != end; i.increment(e)) { std::error_code q; if (i->is_symlink(q)) continue; (i->is_directory(q) ? dirs : files).push_back(i->path()); }
        std::sort(files.begin(), files.end()); std::sort(dirs.begin(), dirs.end()); bool songs = std::any_of(files.begin(), files.end(), [](auto &f) { return kindOf(f.wstring()) == SONGS; });
        for (auto &f : files) one(f, rel, songs); if (level < 20) for (auto &s : dirs) folder(s, level < DEEP ? rel / s.filename() : rel, level + 1); };
    wstring card = lower(root);
    for (auto &s : paths) { if (lower(s).starts_with(card)) { p.same++; continue; }      // already on the card
        fs::path f(s); if (fs::is_directory(f, e)) folder(f, f.filename(), 1); else one(f, L"", false); }
    if (inBooks && !others && pics.size() > 1) {      // only pictures, brought to the books: they are the pages of a comic
        std::sort(pics.begin(), pics.end(), [](auto &a, auto &b) { return StrCmpLogicalW(a.c_str(), b.c_str()) < 0; }); for (auto &f : pics) p.comic.push_back(f.wstring());
        fs::path one = paths.size() == 1 ? fs::path(paths[0]) : pics[0].parent_path(); p.comicName = one.filename().wstring(); p.items.clear(); std::fill(p.count, p.count + KINDS, 0); }
    for (auto &i : p.items) { p.full += i.must && i.make != COMIC ? i.guess : i.size; p.less += i.guess; if (!i.must && i.make == FILM) p.bigFilms++; if (!i.must && i.make == PICTURE) p.bigPictures++; if (i.make == COMIC && i.size > BIG_COMIC) p.bigComics++; }
    return p;
}
void choose(Plan &p, bool smaller) { for (auto &i : p.items) { i.fit = smaller; if (!smaller && i.make == COMIC) i.guess = i.size; else if (!smaller && !i.must) { i.make = AS_IS; i.guess = i.size; } } }
Plan planSave(const vector<wstring> &paths, const wstring &dir)
{
    Plan p; std::error_code e; for (auto &s : paths) { fs::path f(s); Item i; i.from = s; i.dir = dir; i.name = f.filename().wstring(); i.size = i.guess = fs::file_size(f, e); if (e) { e.clear(); if (!p.skipped++) p.firstSkipped = i.name; continue; } if (there(i)) { p.same++; continue; } p.full += i.size; p.items.push_back(i); } p.less = p.full; return p;
}
Plan planBackup(const wstring &root, const wstring &dir)      // saves, states and settings. No games, no media
{
    Plan p; std::error_code e; fs::path r = fs::path(root) / L"retroarch", to(dir);
    auto add = [&](const fs::path &f, const fs::path &rel) { std::error_code q; auto n = fs::file_size(f, q); if (q) return; Item i; i.from = f.wstring(); i.dir = (to / rel.parent_path()).wstring(); i.name = rel.filename().wstring(); i.size = i.guess = n; p.items.push_back(i); p.full = p.less += n; };
    for (auto d : { L"saves", L"states", L"config" }) for (fs::recursive_directory_iterator i(r / d, fs::directory_options::skip_permission_denied, e), end; !e && i != end; i.increment(e)) { std::error_code q; if (i->is_regular_file(q)) add(i->path(), fs::relative(i->path(), r, q)); }
    e.clear(); for (fs::directory_iterator i(r / L"menu", e), end; !e && i != end; i.increment(e)) if (extOf(i->path()) == L"txt") add(i->path(), fs::path(L"menu") / i->path().filename());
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
static DWORD copyOne(const wstring &from, const wstring &dir, const wstring &stem, const wstring &ext, const wstring &root, int level, wstring &why)      // under another name until it is complete, so a half copied file never shows up in the console
{
    std::error_code e; fs::create_directories(longPath(dir), e); fs::path to; for (int n = 1; ; n++) { to = longPath(fs::path(dir) / (stem + (n == 1 ? L"" : L" (" + std::to_wstring(n) + L")") + ext)); if (!fs::exists(to, e)) break; }
    wstring part = to.wstring() + L".part"; DWORD err = 0; copySize = fs::file_size(from, e); if (e) return ERROR_FILE_NOT_FOUND;
    if (!CopyFileExW(from.c_str(), part.c_str(), onCopy, nullptr, nullptr, COPY_FILE_FAIL_IF_EXISTS)) err = GetLastError(); else if (fs::file_size(part, e) != copySize || e) err = ERROR_WRITE_FAULT;
    else { DWORD a = GetFileAttributesW(part.c_str()); if (a != INVALID_FILE_ATTRIBUTES && a & (FILE_ATTRIBUTE_READONLY | FILE_ATTRIBUTE_HIDDEN)) SetFileAttributesW(part.c_str(), FILE_ATTRIBUTE_NORMAL);
        if (level >= 0 && !(why = writeMarks(root, { { (fs::path(dir) / to.filename()).wstring(), level } }, false)).empty()) err = ERROR_CANCELLED;      // marked before it has its name: never on the card without
        else if (!MoveFileExW(part.c_str(), to.c_str(), MOVEFILE_WRITE_THROUGH)) err = GetLastError(); }      // fails rather than replace
    if (err && err != ERROR_FILE_EXISTS) DeleteFileW(part.c_str()); return err;
}
bool startJob(Plan plan, wstring say)
{
    if (progress.busy.exchange(true)) return false;
    unsigned long long total = 0; for (auto &i : plan.items) total += std::max(i.size, 1ull); progress.cancel = false; progress.done = 0; progress.total = total; progress.say(L"Starting");
    std::thread([plan = std::move(plan), say = std::move(say)] {
        SetThreadExecutionState(ES_CONTINUOUS | ES_SYSTEM_REQUIRED); CoInitializeEx(nullptr, COINIT_MULTITHREADED); int ok = 0, bad = 0, n = 0, asWas = 0; wstring why, note, work = workFolder(); doneBefore = 0; std::error_code e;
        for (auto &i : plan.items) {
            if (progress.cancel) break; n++; wstring count = plan.items.size() > 1 ? L" " + std::to_wstring(n) + L" of " + std::to_wstring(plan.items.size()) : L"", stem, ext, from = i.from, err; split(i.name, stem, ext); unsigned long long size = std::max(i.size, 1ull); wstring last = newExt({ .make = AS_IS }, ext); copyShare = size;
            if (i.make != AS_IS) {
                fs::create_directories(work, e); wstring made = work + L"\\made" + newExt(i, ext); DeleteFileW(made.c_str()); const wchar_t *verb = i.pool ? L"Downloading" : i.make == COMIC ? L"Making a comic" : L"Converting"; progress.say(verb + count + L"   " + stem, i.pool ? L"" : L"0%"); double top = .9;
                Part part = [&](double d) { progress.done = doneBefore + (unsigned long long)(std::clamp(d, 0., 1.) * top * size); if (!i.pool) progress.say(verb + count + L"   " + stem, std::to_wstring((int)(d * 100)) + L"%"); if (progress.slow) Sleep(progress.slow); };
                if (i.pool) err = makePool(*i.pool, made, i.fit ? 1280 : 0, part, note);
                else if (i.make == PICTURE) err = makePicture(i.from, made, i.fit || i.must ? PHOTO_SIDE : 0); else if (i.make == SONG) err = makeSong(i.from, made, part); else if (i.make == FILM) err = makeFilm(i.from, made, part);
                else { vector<wstring> pages = i.pages; wstring box = work + L"\\pages"; if (pages.empty()) { fs::remove_all(box, e); err = unpack(i.from, box); if (err.empty()) for (fs::recursive_directory_iterator w(box, e), end; !e && w != end; w.increment(e)) { std::error_code q; if (w->is_regular_file(q) && !w->is_symlink(q) && kindOf(w->path().wstring()) == PHOTOS && w->path().filename().wstring()[0] != L'.' && w->path().wstring().find(L"__MACOSX") == wstring::npos) pages.push_back(w->path().wstring()); } std::sort(pages.begin(), pages.end(), [](auto &a, auto &b) { return StrCmpLogicalW(a.c_str(), b.c_str()) < 0; }); if (err.empty() && pages.empty()) err = L"there are no pictures in it"; } if (err.empty()) err = makeComic(pages, stem, made, i.fit ? 1280 : 0, part); fs::remove_all(box, e); }
                if (progress.cancel) { DeleteFileW(made.c_str()); break; }
                e.clear(); if (err.empty() && !i.from.empty()) { auto t = fs::last_write_time(i.from, e); if (!e) fs::last_write_time(made, t, e); }      // keeps its date, for the album's order and to know it again
                bool original = kindOf(i.from) >= 0 && i.make != COMIC && [&] { bool m; kindOf(i.from, &m); return !m; }();      // one the console may open as it is
                if (err.empty() && original && !i.must && fs::file_size(made, e) >= i.size) { }                                // no gain: keep the original
                else if (err.empty()) { from = made; last = newExt(i, ext); copyShare = size / 10; doneBefore += size - copyShare; }
                else if (original) { asWas++; err.clear(); }                                                                  // could not be converted: better as it is than not at all
                else { if (!bad++) why = err; doneBefore += size; progress.done = doneBefore; continue; }
            }
            progress.say(L"Copying" + count + L"   " + stem + last); wstring mark; DWORD c = copyOne(from, i.dir, stem, last, plan.root, plan.level, mark); if (from != i.from) DeleteFileW(from.c_str());
            if (c) { if (progress.cancel) break; if (!bad++) why = mark.empty() ? errorText(c) : mark; if (c == ERROR_DISK_FULL || c == ERROR_NOT_READY || c == ERROR_WRITE_PROTECT) break; } else ok++;
            doneBefore += copyShare; progress.done = doneBefore;
        }
        fs::remove_all(work, e); wchar_t t[400]; swprintf(t, 400, say.c_str(), ok, ok == 1 ? L"" : L"s"); wstring r = t; int missed = (int)plan.items.size() - ok; bool single = plan.items.size() == 1;
        if (progress.cancel) r = ok || !single ? L"Stopped. " + r : L"Stopped."; else if (missed && single) r = L"Not added: " + why + (why.ends_with(L".") ? L"" : L"."); else if (missed) r += L" " + std::to_wstring(missed) + L" failed: " + why + (why.ends_with(L".") ? L"" : L"."); else if (!note.empty()) r += L" " + note;
        if (asWas) r += L" " + std::to_wstring(asWas) + L" could not be converted and " + (asWas == 1 ? L"was" : L"were") + L" copied as " + (asWas == 1 ? L"it was." : L"they were.");
        if (plan.same) r += L" " + std::to_wstring(plan.same) + L" already there.";
        if (plan.skipped) r += L" " + std::to_wstring(plan.skipped) + L" skipped, the console cannot open " + (plan.skipped == 1 ? L"it" : L"them") + L" (" + plan.firstSkipped + (plan.skipped > 1 ? L", ...)." : L").");
        CoUninitialize(); SetThreadExecutionState(ES_CONTINUOUS); { std::lock_guard g(progress.lock); progress.result = r; progress.bad = (!progress.cancel && missed) || plan.skipped || asWas; progress.finished = true; } progress.busy = false;
    }).detach(); return true;
}
wstring renameEntry(const wstring &root, const Entry &e, const wstring &name)
{
    wstring n = name; while (!n.empty() && (n.back() == L' ' || n.back() == L'.')) n.pop_back(); while (!n.empty() && (n[0] == L' ' || n[0] == L'.')) n.erase(0, 1);
    if (n.empty()) return L"Type a name first."; if (n.find_first_of(L"<>:\"/\\|?*") != wstring::npos) return L"A name cannot contain  < > : \" / \\ | ? *"; if (n.size() > 150) return L"That name is too long.";
    fs::path from(e.path), to = from.parent_path() / (n + from.extension().wstring()); if (to == from) return L"";
    std::error_code q; if (fs::exists(to, q) && lower(to.wstring()) != lower(from.wstring())) return L"There is already a file with that name.";
    bool marked = e.level > 0 || e.level != e.own; if (marked) if (wstring why = writeMarks(root, { { to.wstring(), e.level } }, false); !why.empty()) return L"Not renamed: " + why + L".";      // it stays for the same people, also when "18+" goes from its name
    if (!MoveFileExW(from.c_str(), to.c_str(), 0)) { DWORD err = GetLastError(); if (marked) writeMarks(root, { { to.wstring(), -1 }, { from.wstring(), e.level } }, false); return L"Not renamed: " + errorText(err) + L"."; } if (lower(from.wstring()) != lower(to.wstring())) writeMarks(root, { { from.wstring(), -1 } }, false); return L"";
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
