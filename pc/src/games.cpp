// Games, their saves, and BIOS files: which console a file is for, and where the card keeps it.
// Folders and file types are the factory menu's own table (cubegm/rkgame v1.50) together with our menu's port/front/systems.txt. test/games.py compares the second.
#include "app.h"
#include <shlwapi.h>
#include <algorithm>
#include <filesystem>
#include <fstream>
#include <sstream>
#include <unordered_map>
namespace fs = std::filesystem; using std::string; typedef unsigned long long ull;
const System systems[SYSTEMS] = {
    { L"PlayStation",      L"PS",    L"m3u cue chd pbp iso img bin" }, { L"Nintendo",       L"FC",   L"nes fds unf nfc" },
    { L"Super Nintendo",   L"SFC",   L"sfc smc fig swc bsx gd3 gd7 dx2" }, { L"Game Boy",   L"GB",   L"gb sgb" },
    { L"Game Boy Color",   L"GBC",   L"gbc" },                         { L"Game Boy Advance", L"GBA", L"gba agb gbz" },
    { L"Mega Drive",       L"MD",    L"md gen smd bin" },              { L"Master System",  L"SMS",  L"sms" },
    { L"Game Gear",        L"GG",    L"gg" },                          { L"PC Engine",      L"PCE",  L"pce" },
    { L"Neo Geo Pocket",   L"NGPC",  L"ngp" },                         { L"WonderSwan",     L"WSC",  L"wsc ws" },
    { L"Atari",            L"ATARI", L"a26 a78 a52" },                 { L"Arcade",         L"MAME", L"zip fba" } };
static const int PS = 0, MD = 6, ARCADE = 13;
static wstring lower(wstring s) { CharLowerBuffW(s.data(), (DWORD)s.size()); return s; }
static wstring extOf(const fs::path &p) { wstring e = p.extension().wstring(); return lower(e.empty() ? e : e.substr(1)); }
static int rank(const wstring &ext, const wchar_t *list) { std::wistringstream s(list); wstring w; for (int n = 1; s >> w; n++) if (w == ext) return n; return 0; }      // 1: the best, 0: not in it
static fs::path longPath(const fs::path &p) { wstring s = p.wstring(); return s.size() < 240 || s.starts_with(L"\\\\") ? p : fs::path(L"\\\\?\\" + s); }
static string part(const wstring &p, ull at, size_t n) { std::ifstream f(longPath(p), std::ios::binary); string b(n, 0); f.seekg((std::streamoff)at); f.read(b.data(), n); b.resize((size_t)std::max<std::streamsize>(0, f.gcount())); return b; }
static ull sizeOf(const fs::path &p) { std::error_code e; ull n = fs::file_size(longPath(p), e); return e ? 0 : n; }
static bool isFile(const fs::path &p) { DWORD a = GetFileAttributesW(longPath(p).c_str()); return a != INVALID_FILE_ATTRIBUTES && !(a & FILE_ATTRIBUTE_DIRECTORY); }

// ---- discs: a .cue names its tracks, an .m3u its discs
static wstring wide(const string &s) { for (UINT cp : { (UINT)CP_UTF8, (UINT)CP_ACP }) { int n = MultiByteToWideChar(cp, cp == CP_UTF8 ? MB_ERR_INVALID_CHARS : 0, s.data(), (int)s.size(), nullptr, 0); if (n > 0) { wstring w(n, 0); MultiByteToWideChar(cp, 0, s.data(), (int)s.size(), w.data(), n); return w; } } return L""; }
vector<wstring> discFiles(const wstring &path, wstring *missing)      // what else belongs to it, from the same folder
{
    vector<wstring> out; wstring x = extOf(path); if (x != L"cue" && x != L"m3u") return out; string t = part(path, 0, 1 << 18), l; if (t.starts_with("\xef\xbb\xbf")) t.erase(0, 3); std::istringstream s(t); auto add = [&](const wstring &p) { if (std::none_of(out.begin(), out.end(), [&](auto &q) { return !_wcsicmp(p.c_str(), q.c_str()); })) out.push_back(p); };
    while (std::getline(s, l)) {
        size_t a = l.find_first_not_of(" \t"); if (a == l.npos) continue; l.erase(0, a); while (!l.empty() && strchr("\r \t", l.back())) l.pop_back(); string n;
        if (x == L"m3u") { if (l[0] == '#') continue; n = l; } else { if (_strnicmp(l.c_str(), "FILE", 4) || l.size() < 6) continue; size_t q = l.find('"'), z = l.rfind('"'); if (q != l.npos && z > q) n = l.substr(q + 1, z - q - 1); else { n = l.substr(5); if (size_t k = n.find_last_of(" \t"); k != n.npos) n.resize(k); } }
        if (size_t k = n.find_last_of("/\\"); k != n.npos) n.erase(0, k + 1); if (n.empty()) continue; fs::path f = fs::path(path).parent_path() / wide(n); if (!isFile(f)) { if (missing && missing->empty()) *missing = f.filename().wstring(); continue; }
        add(f.wstring()); if (x == L"m3u") for (auto &g : discFiles(f.wstring(), missing)) add(g); }
    if (fs::path b = fs::path(path).replace_extension(L".sbi"); x == L"cue" && isFile(b)) add(b.wstring()); return out;
}
// ---- which console is it for?
static bool psBios(const wstring &p, wchar_t &region)      // by the emulator's own rules (bios_probe in pcsx_rearmed). region: A, E, J or 0
{
    ull n = sizeOf(p); region = 0; if (n != 512u << 10 && n != 4u << 20) return false; string h = part(p, 0, 0x12c + 13); if (h.size() < 0x12c + 13 || (memcmp(h.data() + 1, "\0\x08\x3c\x3f", 4) && memcmp(h.data() + 0x12c, "PS compatible", 13))) return false;
    string t = part(p, 0x7ff51, 2); if (t.size() == 2 && t[0] == ' ' && strchr("AEJ", t[1])) region = t[1]; return true;
}
static int disc(const wstring &p, ull n, wstring &why)      // PlayStation, or UNSURE when nothing in it says so
{
    string raw = part(p, 0, 16); bool r = raw.size() == 16 && !memcmp(raw.data(), "\0\xff\xff\xff\xff\xff\xff\xff\xff\xff\xff\0", 12); string v = part(p, r ? 16 * 2352 + 24 : 16 * 2048, 40), id = v.size() == 40 ? v.substr(8, 32) : ""; bool iso = v.size() == 40 && !memcmp(v.data() + 1, "CD001", 5);
    if (r && !iso) { v = part(p, 16 * 2352 + 16, 40); if (v.size() == 40 && !memcmp(v.data() + 1, "CD001", 5)) iso = true, id = v.substr(8, 32); }
    if (iso && id.starts_with("PSP GAME")) { why = L"is a PSP game"; return NOTHERE; } if (n > 900000000ull) { why = L"is too large for a PlayStation 1 disc"; return NOTHERE; }
    if (iso && id.starts_with("PLAYSTATION")) return PS; if (part(p, r ? 16 : 0, 14) == "SEGADISCSYSTEM" || iso) { why = L"is not a PlayStation disc"; return NOTHERE; } return r ? PS : UNSURE;
}
bool zipList(const wstring &p, vector<std::pair<wstring, ull>> &out)      // the names inside, from the list at its end
{
    ull n = sizeOf(p); if (n < 22) return false; size_t k = (size_t)std::min<ull>(n, 66000); string t = part(p, n - k, k); size_t e = t.rfind("PK\5\6"); if (e == t.npos || e + 22 > t.size()) return false; auto u = [](const string &s, size_t i, int b) { ull v = 0; for (int j = b; j--;) v = v << 8 | (BYTE)s[i + j]; return v; };
    ull size = u(t, e + 12, 4), at = u(t, e + 16, 4); if (size > 16u << 20 || at + size > n) return false; string d = part(p, at, (size_t)size); for (size_t i = 0; i + 46 <= d.size() && !d.compare(i, 4, "PK\1\2"); ) { size_t l = (size_t)u(d, i + 28, 2); if (i + 46 + l > d.size()) break; wstring w = wide(d.substr(i + 46, l)); if (!w.empty() && w.back() != L'/') out.push_back({ w, u(d, i + 24, 4) }); i += 46 + l + (size_t)u(d, i + 30, 2) + (size_t)u(d, i + 32, 2); } return true;
}
static int byExt(const wstring &x) { if (x == L"bin" || x == L"zip") return UNSURE; for (int i = 0; i < SYSTEMS; i++) if (rank(x, systems[i].ext)) return i; return NOGAME; }
static bool archive(const wstring &x) { return x == L"zip" || x == L"7z" || x == L"rar"; }
bool mayBeGame(const wstring &path) { wstring x = extOf(path); return byExt(x) != NOGAME || archive(x) || x == L"rom"; }
int gameOf(const wstring &path, bool here, int hint, Found &f)      // here: brought to Games or BIOS, so a doubtful file is a game. hint: the console the user named
{
    wstring x = extOf(path), n = lower(fs::path(path).filename().wstring()); f = {}; f.size = sizeOf(path); auto unsure = [&] { return hint >= 0 ? hint : here ? UNSURE : NOGAME; };
    if (x == L"zip") {
        vector<std::pair<wstring, ull>> in; if (!zipList(path, in) || in.empty()) { if (!here) return NOGAME; f.why = L"is damaged"; return NOTHERE; } ull all = 0, bin = 0; int s = NOGAME, bins = 0, other = 0, rest = 0; bool bios = false;
        for (auto &[w, z] : in) { wstring y = extOf(w), m = lower(fs::path(w).filename().wstring()); all += z; int k = y == L"bin" ? NOGAME : byExt(y); if (y == L"md" && z < 65536) k = NOGAME; if (k >= 0 && k != ARCADE) { if (s < 0 || k == PS) s = k; } else if (y == L"bin") { bins++; bin = std::max(bin, z); if (z == 512u << 10 && m.starts_with(L"scph") || m == L"gba_bios.bin") bios = true; } else if (m == L"disksys.rom") bios = true; else if (rank(y, L"exe dll msi doc docx xls xlsx ppt pptx htm html js py png jpg jpeg gif webp mp3 flac mp4 mkv pdf epub apk jar ttf")) other++; else if (y != L"txt" && y != L"nfo") rest++; }
        if (bios) { f.unpack = true; f.size = all; return BIOSIN; } if (s < 0 && bins && bin > 20000000) s = PS; if (s == PS) { f.unpack = true; f.size = all; return PS; } if (s >= 0) return s; if (hint >= 0) return hint; if (other || !(bins + rest)) return NOGAME; if (in.size() == 1) return unsure();
        return here || (n.size() <= 16 && n.find(L' ') == n.npos) ? ARCADE : NOGAME; }
    if (x == L"7z" || x == L"rar") { if (!here) return NOGAME; f.unpack = true; f.size *= 2; return hint >= 0 ? hint : PS; }
    if (x == L"md") { string h = part(path, 0x100, 5); return h.find("SEGA") != h.npos || (here && f.size > 65536) ? MD : NOGAME; }
    if (x == L"cue" || x == L"m3u") {
        wstring miss; f.with = discFiles(path, &miss); if (!miss.empty() || f.with.empty()) { f.why = miss.empty() ? L"names no disc" : L"needs " + miss + L", which is missing"; return NOTHERE; } for (auto &w : f.with) f.size += sizeOf(w);
        if (x == L"cue" && extOf(f.with[0]) == L"bin") { int s = disc(f.with[0], sizeOf(f.with[0]), f.why); if (s == NOTHERE) return s; f.why.clear(); } return PS; }
    if (x == L"pbp") { string h = part(path, 0, 40); if (h.size() < 40 || memcmp(h.data(), "\0PBP", 4)) { f.why = L"is damaged"; return NOTHERE; } ull at = (BYTE)h[36] | (BYTE)h[37] << 8 | (BYTE)h[38] << 16 | (ull)(BYTE)h[39] << 24; string d = part(path, at, 8); if (d == "PSISOIMG" || d == "PSTITLEI") return PS; f.why = L"is a PSP game"; return NOTHERE; }
    if (x == L"chd") { if (f.size <= 900000000ull) return PS; f.why = L"is too large for a PlayStation 1 disc"; return NOTHERE; }
    if (x == L"iso" || x == L"img") { int s = disc(path, f.size, f.why); if (s != UNSURE) return s; if (hint == PS) return PS; f.why = L"is not a PlayStation disc"; return NOTHERE; }
    if (x == L"bin") {
        string h = part(path, 0x100, 5); if (h.find("SEGA") != h.npos) return MD; int s = f.size > 300000 ? disc(path, f.size, f.why) : UNSURE; if (s == UNSURE) { f.why.clear(); return n.find(L"(track") != n.npos || (n.starts_with(L"track") && f.size > 300000) ? (f.why = L"is one track of a disc. Upload its .cue file", NOTHERE) : unsure(); }
        if (s == PS && (n.find(L"(track") != n.npos || n.starts_with(L"track") || f.size < 8u << 20)) { f.why = L"is one track of a disc. Upload its .cue file"; return NOTHERE; } return s; }
    int s = byExt(x); return s == ARCADE || s == UNSURE ? unsure() : s;
}
std::set<wstring> menuFolders(const wstring &root)      // the folders our own menu opens: those whose emulator is on the card
{
    std::set<wstring> out; std::ifstream f(fs::path(root) / L"retroarch\\menu\\systems.txt"); string l; while (std::getline(f, l)) { if (l.empty() || l[0] == '#') continue; vector<string> v; std::istringstream s(l); string p; while (std::getline(s, p, '|')) { size_t a = p.find_first_not_of(" \t\r"), b = p.find_last_not_of(" \t\r"); v.push_back(a == p.npos ? "" : p.substr(a, b - a + 1)); } if (v.size() < 5 || !isFile(root + L"retroarch\\cores\\" + wide(v[2]))) continue; std::istringstream d(v[4]); while (d >> p) out.insert(wide(p)); } return out;
}
static wstring stemOf(const wstring &p) { return fs::path(p).stem().wstring(); }
// ---- the Original menu does not look into its folders: it shows what <folder>\filelist.csv names (InitFileinfo in rkgame), and reads that anew when its date has changed.
// A line is the file, its name, its Chinese name. All three have to be there: for a missing one it takes the line before (test/factory_list.sh shows it). The .txt form, with | in between, counts only without a .csv.
bool inOriginal(int sys, const wstring &file) { return sys != PS && utf8(fs::path(file).filename().wstring()).size() < 240; }      // PlayStation has our own menu. Longer names do not fit in the memory it keeps for them
wstring originalList(const wstring &root, int sys, const vector<wstring> &add, const vector<wstring> &drop)
{
    wstring dir = root + systems[sys].folder + L"\\", file = dir + L"filelist.csv"; bool csv = isFile(file) || !isFile(dir + L"filelist.txt"); if (!csv) file = dir + L"filelist.txt"; bool there = isFile(file); if (!there && add.empty()) return L""; if (sizeOf(file) > 32u << 20) return L"it is too large"; string t, out, top, mine; std::set<wstring> gone, have; for (auto &d : drop) gone.insert(lower(d));
    if (there) { HANDLE h = CreateFileW(longPath(file).c_str(), GENERIC_READ, FILE_SHARE_READ, nullptr, OPEN_EXISTING, 0, nullptr); if (h == INVALID_HANDLE_VALUE) return errorText(GetLastError()); t.resize((size_t)sizeOf(file)); DWORD n = 0; bool ok = ReadFile(h, t.data(), (DWORD)t.size(), &n, nullptr) && n == t.size(); DWORD e = GetLastError(); CloseHandle(h); if (!ok) return errorText(e); }
    size_t i = 0; if (t.starts_with("\xef\xbb\xbf")) top = t.substr(0, i = 3); bool head = true, cut = false;
    while (i < t.size()) {
        size_t e = t.find('\n', i); e = e == t.npos ? t.size() : e + 1; string l = t.substr(i, e - i), f; i = e; if (head && l.starts_with("//")) { top += l; continue; } head = false;
        if (csv && l[0] == '"') { for (size_t k = 1; k < l.size(); k++) { if (l[k] == '"') { if (k + 1 < l.size() && l[k + 1] == '"') k++; else break; } f += l[k]; } } else f = l.substr(0, l.find_first_of(csv ? ",\r\n" : "|\r\n")); wstring n = lower(wide(f)); if (!n.empty() && gone.count(n)) { cut = true; continue; } have.insert(n); out += l; }
    for (auto &a : add) { if (!have.insert(lower(a)).second) continue; auto put = [&](const string &s) { string q; for (char c : s) q += c == '"' ? "\"\"" : string(1, c); mine += csv && s.find_first_of(",\"") != s.npos ? "\"" + q + "\"" : s; }; string n = utf8(stemOf(a)); put(utf8(a)); mine += csv ? ',' : '|'; put(n); mine += csv ? ',' : '|'; put(n); mine += '\n'; }      // new ones first, where they are easily found
    if (mine.empty() && !cut) return L""; if (!top.empty() && top.back() != '\n' && top.size() > 3) top += '\n'; return swapIn(file, top + mine + out);
}
// ---- what is on the card
struct Listed { wstring path; ull size; long long time; bool dir; };
static vector<Listed> listing(const wstring &dir)
{
    vector<Listed> v; WIN32_FIND_DATAW d; HANDLE h = FindFirstFileExW((longPath(dir).wstring() + L"\\*").c_str(), FindExInfoBasic, &d, FindExSearchNameMatch, nullptr, FIND_FIRST_EX_LARGE_FETCH); if (h == INVALID_HANDLE_VALUE) return v;
    do if (d.cFileName[0] != L'.' && !(d.dwFileAttributes & FILE_ATTRIBUTE_REPARSE_POINT)) v.push_back({ dir + L"\\" + d.cFileName, (ull)d.nFileSizeHigh << 32 | d.nFileSizeLow, (long long)d.ftLastWriteTime.dwHighDateTime << 32 | d.ftLastWriteTime.dwLowDateTime, !!(d.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) }); while (FindNextFileW(h, &d)); FindClose(h); return v;
}
static void gamesIn(vector<Entry> &out, const wstring &dir, int sys, int deep)      // the console's own rules (scan and games in port/front/front.c): one folder deep, the same game twice counts once
{
    auto l = listing(dir); std::map<wstring, ull> size; std::set<wstring> taken; for (auto &f : l) if (!f.dir) size[lower(f.path)] = f.size; std::map<wstring, size_t> best; size_t from = out.size();
    for (auto &f : l) { wstring x = extOf(f.path); if (f.dir) { if (deep) gamesIn(out, f.path, sys, deep - 1); continue; } from = std::min(from, out.size()); if (x == L"cue" || x == L"m3u") for (auto &w : discFiles(f.path)) taken.insert(lower(w)); }
    for (auto &f : l) {
        if (f.dir) continue; wstring x = extOf(f.path), n = lower(f.path); int s = sys; if (s < 0) { s = x == L"bin" ? PS : byExt(x); if (s < 0 || s == ARCADE) continue; } int r = rank(x, systems[s].ext); if (!r && x == L"zip" && s != PS && sys >= 0) r = 99; if (!r || taken.count(n) || (s == PS && x == L"bin" && (n.find(L"(track") != n.npos || f.size < 8u << 20))) continue;
        Entry e; e.path = f.path; e.name = stemOf(f.path); e.folder = systems[s].name; e.ext = x; e.kind = GAME; e.size = f.size; e.time = f.time; e.sys = s; for (auto &w : discFiles(f.path)) { e.with.push_back(w); auto z = size.find(lower(w)); if (z != size.end()) e.size += z->second; }
        wstring key = lower(e.name) + L"|" + std::to_wstring(s); auto b = best.find(key); if (b == best.end()) { best[key] = out.size(); out.push_back(std::move(e)); continue; }
        Entry &o = out[b->second]; if (rank(x, systems[s].ext) && rank(x, systems[s].ext) < rank(o.ext, systems[s].ext)) std::swap(o, e); o.with.push_back(e.path); o.size += e.size; for (auto &w : e.with) if (std::find(o.with.begin(), o.with.end(), w) == o.with.end()) o.with.push_back(w); }
}
struct SaveFile { Entry e; wstring stem, folder; bool original; };
static void savesIn(const wstring &root, std::unordered_multimap<wstring, SaveFile> &out)
{
    auto add = [&](const Listed &f, const wstring &stem, const wstring &name, const wstring &folder, bool original, const wstring &pic = L"") { SaveFile s; s.e.path = f.path; s.e.name = name; s.e.folder = original ? L"Original menu" : L""; s.e.ext = extOf(f.path); s.e.kind = SAVED; s.e.size = f.size; s.e.time = f.time; if (!pic.empty()) s.e.with.push_back(pic); s.stem = lower(stem); s.folder = lower(folder); s.original = original; out.emplace(s.stem, std::move(s)); };
    auto each = [&](const wstring &dir, const std::function<void(const vector<Listed> &, const wstring &)> &go) { auto top = listing(root + dir); go(top, L""); for (auto &d : top) if (d.dir) go(listing(d.path), fs::path(d.path).filename().wstring()); };
    each(L"retroarch\\saves", [&](auto &l, auto &folder) { for (auto &f : l) if (!f.dir) add(f, stemOf(f.path), rank(extOf(f.path), L"mcd mcr") ? L"Memory card" : L"Game save", folder, false); });
    each(L"retroarch\\states", [&](auto &l, auto &folder) { std::set<wstring> have; for (auto &f : l) have.insert(f.path); for (auto &f : l) { wstring n = fs::path(f.path).filename().wstring(); size_t k = lower(n).rfind(L".state"); if (f.dir || k == n.npos || !k || lower(n).ends_with(L".png")) continue; wstring t = n.substr(k + 6); if (t.find_first_not_of(L"0123456789") != t.npos && lower(t) != L".auto") continue; wstring pic = f.path + L".png"; add(f, n.substr(0, k), t.empty() ? L"Saved state" : t[0] == L'.' ? L"Automatic saved state" : L"Saved state " + t, folder, false, have.count(pic) ? pic : L""); } });
    each(L"cubegm\\saves", [&](auto &l, auto &folder) { for (auto &f : l) if (!f.dir && rank(extOf(f.path), L"sav srm flash eep nv")) add(f, stemOf(f.path), L"Game save", folder, true); });
    each(L"cubegm\\states", [&](auto &l, auto &folder) { std::set<wstring> have; for (auto &f : l) have.insert(lower(f.path)); for (auto &f : l) { wstring x = extOf(f.path); if (f.dir || x.size() != 3 || !iswdigit(x[2]) || (!x.starts_with(L"sv") && !x.starts_with(L"ps"))) continue; wstring other = fs::path(f.path).replace_extension((x[0] == L's' ? L".ps" : L".sv") + x.substr(2)).wstring(); bool two = have.count(lower(other)); if (two && x[0] == L's') continue; add(f, stemOf(f.path), L"Saved state " + x.substr(2), folder, true, two ? other : L""); } });      // its PlayStation states are two files
}
static const struct { const wchar_t *name, *dir, *file, *say; ull size; bool factory; } biosList[] = {
    { L"PlayStation, USA",    L"retroarch\\system", L"scph5501.bin", L"Optional. Some games run better", 0, false }, { L"PlayStation, Europe", L"retroarch\\system", L"scph5502.bin", L"Optional. Some games run better", 0, false }, { L"PlayStation, Japan",  L"retroarch\\system", L"scph5500.bin", L"Optional. Some games run better", 0, false },
    { L"Game Boy Advance",    L"cubegm\\cores", L"gba_bios.bin", L"Optional", 16384, false }, { L"Famicom Disk System", L"cubegm\\cores", L"disksys.rom", L"Needed for .fds games", 8192, false }, { L"Atari 5200", L"cubegm\\cores", L"5200.rom", L"Optional", 2048, false }, { L"Atari 7800", L"cubegm\\cores", L"7800 BIOS (U).rom", L"Optional", 4096, false },
    { L"Neo Geo", L"cubegm\\cores\\bios", L"neogeo.zip", L"Needed for Neo Geo games", 0, true }, { L"Arcade, PGM", L"cubegm\\cores\\bios", L"pgm.zip", L"Needed for PGM games", 0, true } };
int biosOf(const wstring &path, wstring &dir, wstring &file)      // its place in the list, or -1. dir and file: where it goes, under the name the emulator looks for
{
    wstring n = lower(fs::path(path).filename().wstring()), x = extOf(path); wchar_t r; int k = -1; if (x != L"bin" && x != L"rom" && x != L"zip") return -1; ull z = sizeOf(path);
    if (x == L"zip") k = n == L"neogeo.zip" ? 7 : n == L"pgm.zip" ? 8 : -1; else if (psBios(path, r)) k = r == L'E' ? 1 : r == L'J' ? 2 : 0;
    else if (z == 16384 && (n == L"gba_bios.bin" || part(path, 0, 4) == string("\x18\0\0\xea", 4))) k = 3; else if (z == 8192 && (n == L"disksys.rom" || part(path, 8186, 6) == "\x8b\xe1\x24\xee\xc7\xe1")) k = 4; else if (z == 2048 && n.find(L"5200") != n.npos) k = 5; else if (z == 4096 && n.find(L"7800") != n.npos) k = 6;
    if (k < 0) return -1; dir = biosList[k].dir; file = k < 3 && x == L"bin" && (n.starts_with(L"scph") || n == L"psxonpsp660.bin") && n.find(L' ') == n.npos ? n : biosList[k].file; return k;
}
static void biosIn(const wstring &root, vector<Entry> &out)
{
    for (int k = 0; k < (int)std::size(biosList); k++) {
        auto &b = biosList[k]; Entry e; e.name = b.name; e.kind = BIOSFILE; e.sys = k; e.fixed = b.factory; bool any = false; auto have = [&](const Listed &f) { e.path = f.path; e.size = f.size; e.time = f.time; e.folder = fs::path(f.path).filename().wstring(); e.ext = extOf(f.path); out.push_back(e); any = true; };
        for (auto &f : listing(root + b.dir)) { wchar_t r; if (f.dir) continue; if (k < 3) { if ((f.size == 512u << 10 || f.size == 4u << 20) && psBios(f.path, r) && (r == L'E' ? 1 : r == L'J' ? 2 : 0) == k) have(f); } else if (!_wcsicmp(fs::path(f.path).filename().c_str(), b.file)) have(f); }
        if (!any) { e.path = wstring(L"?") + b.file; e.folder = b.say; e.size = 0; out.push_back(e); } }
}
std::atomic<ull> gameBytes;
static ull bytesIn(const wstring &dir, int deep) { ull n = 0; for (auto &f : listing(dir)) n += f.dir ? deep ? bytesIn(f.path, deep - 1) : 0 : f.size; return n; }
void scanGames(const wstring &root, vector<Entry> &out)
{
    ull bytes = bytesIn(root + L"roms", 3); for (auto &s : systems) bytes += bytesIn(root + s.folder, 3); gameBytes = bytes;
    vector<Entry> g; for (int i = 0; i < SYSTEMS; i++) gamesIn(g, root + systems[i].folder, i, 1); gamesIn(g, root + L"roms", -1, 1); std::unordered_multimap<wstring, SaveFile> saves; savesIn(root, saves);
    std::sort(g.begin(), g.end(), [](const Entry &a, const Entry &b) { int r = StrCmpLogicalW(a.name.c_str(), b.name.c_str()); return r ? r < 0 : a.sys != b.sys ? a.sys < b.sys : a.path < b.path; }); vector<Entry> s;
    for (auto &e : g) {
        std::set<wstring> stems = { lower(e.name) }, done; for (auto &w : e.with) stems.insert(lower(stemOf(w))); size_t from = s.size(); wstring own = lower(systems[e.sys].folder);
        for (auto &t : stems) for (auto [i, z] = saves.equal_range(t); i != z; ++i) {
            auto &f = i->second; bool ps = f.folder.starts_with(L"pcsx"); if (f.original ? (f.folder.empty() ? e.sys == PS || e.sys == ARCADE : f.folder != own) : ps != (e.sys == PS)) continue;      // Tetris for the one is not Tetris for the other
            if (done.insert(f.e.path).second) { s.push_back(f.e); s.back().game = e.path; s.back().sys = e.sys; if (e.sys == PS && s.back().ext == L"srm") s.back().name = L"Memory card"; } }
        std::sort(s.begin() + from, s.end(), [](const Entry &a, const Entry &b) { return a.time != b.time ? a.time > b.time : a.path < b.path; }); e.saves = (int)(s.size() - from); }
    out.insert(out.end(), g.begin(), g.end()); out.insert(out.end(), s.begin(), s.end()); biosIn(root, out);
}
