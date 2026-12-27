// New versions from the project's releases on GitHub: looking, downloading, putting them on the card, and going back.
// Order: everything is downloaded and checked on the PC, the old files are kept in retroarch\previous, the new ones are written beside the
// old ones and read back from the card itself, and only then swapped. The menu comes last: its number says which version the card has.
#include "app.h"
#include <winrt/Windows.Foundation.h>
#include <winrt/Windows.Foundation.Collections.h>
#include <winrt/Windows.Data.Json.h>
#include <winhttp.h>
#include <bcrypt.h>
#include <objbase.h>
#include <algorithm>
#include <filesystem>
#include <fstream>
#include <thread>
namespace fs = std::filesystem; using namespace winrt::Windows::Data::Json; using std::string; typedef unsigned long long ull;
wstring updateSite;
static const wchar_t *const HOME = L"github.com", *const PLACE = L"/LukieD4/SF3001-CONSOLE-HANDHELD/releases/latest/download/", *const FRONT = L"retroarch/menu/front";
struct Fail { wstring why; };

// ---- files
struct Sum { BCRYPT_HASH_HANDLE h = nullptr; Sum() { if (BCryptCreateHash(BCRYPT_SHA256_ALG_HANDLE, &h, nullptr, 0, nullptr, 0, 0)) throw Fail{ L"Windows could not check a file" }; } ~Sum() { BCryptDestroyHash(h); } void add(const void *p, size_t n) { BCryptHashData(h, (PUCHAR)p, (ULONG)n, 0); }
    string text() { BYTE b[32]; BCryptFinishHash(h, b, 32, 0); string s; char t[3]; for (BYTE x : b) snprintf(t, 3, "%02x", x), s += t; return s; } };
static string sumOf(const vector<BYTE> &b) { Sum s; s.add(b.data(), b.size()); return s.text(); }
static bool isFile(const wstring &p) { DWORD a = GetFileAttributesW(p.c_str()); return a != INVALID_FILE_ATTRIBUTES && !(a & FILE_ATTRIBUTE_DIRECTORY); }
static string sumFile(const wstring &p, bool fromCard = false)      // "" when it cannot be read. fromCard: past Windows' memory of the file, so what is really on the card
{
    HANDLE f = CreateFileW(p.c_str(), GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_DELETE, nullptr, OPEN_EXISTING, fromCard ? FILE_FLAG_NO_BUFFERING : FILE_FLAG_SEQUENTIAL_SCAN, nullptr); if (f == INVALID_HANDLE_VALUE) return "";
    const DWORD N = 1 << 20; BYTE *b = (BYTE *)VirtualAlloc(nullptr, N, MEM_COMMIT | MEM_RESERVE, PAGE_READWRITE); Sum s; bool ok = b; DWORD n = 0; while (ok && (ok = ReadFile(f, b, N, &n, nullptr)) && n) s.add(b, n); if (b) VirtualFree(b, 0, MEM_RELEASE); CloseHandle(f); return ok ? s.text() : "";
}
static void writeFile(const wstring &p, const vector<BYTE> &d)
{
    std::error_code e; fs::create_directories(fs::path(p).parent_path(), e); HANDLE f = CreateFileW(p.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS, FILE_FLAG_WRITE_THROUGH, nullptr); if (f == INVALID_HANDLE_VALUE) throw Fail{ errorText(GetLastError()) };
    bool ok = true; DWORD w = 0, err = 0; for (size_t at = 0; ok && at < d.size(); at += w) { ok = WriteFile(f, d.data() + at, (DWORD)std::min<size_t>(1 << 20, d.size() - at), &w, nullptr) && w; } if (!ok) err = GetLastError(); if (ok && !FlushFileBuffers(f)) { ok = false; err = GetLastError(); } CloseHandle(f); if (!ok) throw Fail{ errorText(err) };
}
static wstring onDisk(const wstring &root, wstring p) { std::replace(p.begin(), p.end(), L'/', L'\\'); return root + p; }
static bool allowed(const wstring &p)      // the only places an update may write to. Never games, saves, settings or the passcode
{
    if (p.find(L"..") != p.npos || p.find_first_of(L"\\:*?\"<>|") != p.npos || p.ends_with(L"/")) return false; for (auto n : { L"lock.txt", L"settings.txt", L"favourites.txt", L"recent.txt", L"played.txt", L"music.txt", L"light.txt", L"places.txt", L"parental.txt", L"allowed.txt", L"flags.txt" }) if (p == wstring(L"retroarch/menu/") + n) return false;
    if (p == L"retroarch/retroarch" || p == L"retroarch/start.sh") return true; for (auto d : { L"retroarch/menu/", L"retroarch/cores/", L"retroarch/info/", L"retroarch/boot/", L"rootfs/usr/lib/", L"rootfs/usr/bin/", L"cubegm/cores/" }) if (p.starts_with(d) && p.size() > wcslen(d)) return true; return false;
}

// ---- the site
static vector<BYTE> fetch(const wstring &name, ull most, const std::function<void(ull)> &part)
{
    struct H { HINTERNET h; ~H() { if (h) WinHttpCloseHandle(h); } operator HINTERNET() { return h; } }; bool fake = !updateSite.empty(); size_t c = updateSite.find(L':');
    H s{ WinHttpOpen(L"SF3001 updater", WINHTTP_ACCESS_TYPE_AUTOMATIC_PROXY, nullptr, nullptr, 0) }; WinHttpSetTimeouts(s, 10000, 10000, 20000, 20000); H k{ WinHttpConnect(s, fake ? updateSite.substr(0, c).c_str() : HOME, fake ? (INTERNET_PORT)_wtoi(updateSite.substr(c + 1).c_str()) : INTERNET_DEFAULT_HTTPS_PORT, 0) };
    H q{ WinHttpOpenRequest(k, L"GET", (wstring(PLACE) + name).c_str(), nullptr, nullptr, nullptr, (fake ? 0 : WINHTTP_FLAG_SECURE) | WINHTTP_FLAG_REFRESH) }; DWORD no = WINHTTP_DISABLE_COOKIES; WinHttpSetOption(q, WINHTTP_OPTION_DISABLE_FEATURE, &no, sizeof no);      // GitHub sends us on to where the files are; never from https to http
    DWORD code = 0, n = sizeof code; if (!WinHttpSendRequest(q, nullptr, 0, nullptr, 0, 0, 0) || !WinHttpReceiveResponse(q, nullptr) || !WinHttpQueryHeaders(q, WINHTTP_QUERY_STATUS_CODE | WINHTTP_QUERY_FLAG_NUMBER, nullptr, &code, &n, nullptr)) throw Fail{ L"GitHub could not be reached" };
    if (code == 404) throw Fail{ L"there is no release yet" }; if (code != 200) throw Fail{ L"GitHub answered " + std::to_wstring(code) }; vector<BYTE> b;
    for (;;) { if (progress.cancel && part) throw Fail{ L"stopped" }; size_t at = b.size(); b.resize(at + 65536); DWORD got = 0; if (!WinHttpReadData(q, b.data() + at, 65536, &got)) throw Fail{ L"the connection broke off" }; b.resize(at + got); if (!got) return b; if (b.size() > most) throw Fail{ L"a file there is too large" }; if (part) { part(b.size()); if (progress.slow) Sleep(progress.slow); } }
}
int versionNumber(const wstring &v) { int a = 0, b = 0; swscanf_s(v.c_str(), L"%d.%d", &a, &b); return a * 1000 + b; }
static Asset asset(const JsonObject &o) { Asset a{ wstring(o.GetNamedString(L"name")), winrt::to_string(o.GetNamedString(L"sha256")), (ull)o.GetNamedNumber(L"size") }; if (a.name.empty() || a.name.find_first_of(L"/\\:?#%") != wstring::npos || a.sha.size() != 64 || a.size > 200u << 20) throw Fail{ L"the release is not complete" }; return a; }
Update lookUpUpdate()
{
    Update u; try {
        auto b = fetch(L"update.json", 1 << 20, nullptr); auto o = JsonObject::Parse(winrt::to_hstring(std::string_view((const char *)b.data(), b.size()))); if ((int)o.GetNamedNumber(L"format") != 1) throw Fail{ L"this app is too old for it. Get the new one from GitHub" };
        u.build = (int)o.GetNamedNumber(L"build"); u.app = o.GetNamedString(L"app"); u.notes = o.GetNamedString(L"notes", L""); u.exe = asset(o.GetNamedObject(L"exe")); u.firmware = asset(o.GetNamedObject(L"firmware"));
        for (auto v : o.GetNamedArray(L"files")) { auto f = v.GetObject(); NewFile n; n.path = f.GetNamedString(L"path"); n.sha = winrt::to_string(f.GetNamedString(L"sha256")); n.size = (ull)f.GetNamedNumber(L"size"); n.patch = f.GetNamedString(L"patch", L""); n.original = winrt::to_string(f.GetNamedString(L"original", L"")); if (!allowed(n.path) || n.sha.size() != 64) throw Fail{ L"it wants to change a file it should not" }; u.files.push_back(n); }
        for (auto kv : o.GetNamedObject(L"needs")) u.needs[wstring(kv.Key())] = winrt::to_string(kv.Value().GetString()); if (u.files.empty() || u.files.back().path != FRONT || u.build <= 0) throw Fail{ L"the release is not complete" };
    } catch (Fail &f) { u.error = f.why; } catch (winrt::hresult_error &) { u.error = L"the release is not complete"; } return u;
}

// ---- the card
static int numberIn(const string &b, const char *mark) { size_t i = b.find(mark); return i == b.npos ? 0 : atoi(b.c_str() + i + strlen(mark)); }
int cardBuild(const wstring &root) { std::ifstream f(fs::path(onDisk(root, FRONT)), std::ios::binary); string b(8u << 20, 0); f.read(b.data(), b.size()); b.resize((size_t)f.gcount()); return numberIn(b, "SF3001-BUILD:"); }      // 0: from before there were releases
// retroarch\previous\state.txt: "open|done|back FROM TO", then "old PATH" for each file kept and "new PATH" for each there was none of
struct Kept { string state; int from = 0, to = 0; vector<std::pair<bool, wstring>> files; };
static wstring keptDir(const wstring &root) { return root + L"retroarch\\previous\\"; }
static Kept readKept(const wstring &root) { Kept k; std::ifstream f(fs::path(keptDir(root) + L"state.txt")); string w, p; if (!(f >> k.state >> k.from >> k.to)) return {}; while (f >> w && std::getline(f >> std::ws, p)) { wstring n(winrt::to_hstring(p)); if (allowed(n)) k.files.push_back({ w == "old", n }); } return k; }
static void writeKept(const wstring &root, const Kept &k) { string s = k.state + " " + std::to_string(k.from) + " " + std::to_string(k.to) + "\n"; for (auto &f : k.files) s += (f.first ? "old " : "new ") + winrt::to_string(f.second) + "\n"; wstring n = keptDir(root) + L"state.new"; writeFile(n, { s.begin(), s.end() }); if (!MoveFileExW(n.c_str(), (keptDir(root) + L"state.txt").c_str(), MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH)) throw Fail{ errorText(GetLastError()) }; }
static bool canGoBack(const wstring &root, const Kept &k) { return k.state == "done" && cardBuild(root) == k.to; }      // another build was put there some other way: the kept files would not fit beside it
int previousBuild(const wstring &root) { auto k = readKept(root); return canGoBack(root, k) ? k.from : -1; }
int skippedBuild(const wstring &root) { auto k = readKept(root); return k.state == "back" ? k.to : 0; }
static void rightCard(const wstring &root, DWORD serial) { wstring why = cardIsOurs(root, serial); if (!why.empty()) throw Fail{ why }; }
struct Write { wstring path; vector<BYTE> data; string sha; };
static void place(const wstring &root, DWORD serial, const vector<Write> &w, const std::function<void(double)> &part)      // all beside the old files first, then all swapped
{
    size_t at = 0; try { for (auto &x : w) { if (progress.cancel) throw Fail{ L"stopped" }; wstring n = onDisk(root, x.path) + L".new"; writeFile(n, x.data); if (sumFile(n, true) != x.sha) throw Fail{ L"the card did not keep what was written to it" }; part((double)++at / w.size()); if (progress.slow) Sleep(progress.slow); } rightCard(root, serial); }
    catch (Fail &) { for (auto &x : w) DeleteFileW((onDisk(root, x.path) + L".new").c_str()); throw; }
    for (auto &x : w) { wstring p = onDisk(root, x.path); bool ok = false; for (int i = 0; i < 20 && !(ok = MoveFileExW((p + L".new").c_str(), p.c_str(), MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH)); i++) Sleep(100); if (!ok) throw Fail{ errorText(GetLastError()) + L" (" + fs::path(p).filename().wstring() + L"). Start the update again" }; }
}
static vector<BYTE> patched(vector<BYTE> d, const vector<BYTE> &p)      // release/cubevol.py says how a patch is made up
{
    auto n = [&](size_t i) { if (i + 4 > p.size()) throw Fail{ L"the update is damaged" }; return p[i] | p[i + 1] << 8 | p[i + 2] << 16 | (unsigned)p[i + 3] << 24; }; if (p.size() < 8 || memcmp(p.data(), "SF3P", 4)) throw Fail{ L"the update is damaged" }; size_t at = 8;
    for (unsigned k = n(4); k; k--) { size_t o = n(at), l = n(at + 4); at += 8; if (o + l > d.size() || at + l > p.size()) throw Fail{ L"the update is damaged" }; memcpy(d.data() + o, p.data() + at, l); at += l; } return d;
}
static void job(std::function<wstring()> work, const wstring &failed)
{
    if (progress.busy.exchange(true)) return; progress.cancel = false; progress.done = 0; progress.total = 1000; progress.say(L"Starting", L" ");
    std::thread([=] { SetThreadExecutionState(ES_CONTINUOUS | ES_SYSTEM_REQUIRED); CoInitializeEx(nullptr, COINIT_MULTITHREADED); wstring r; bool bad = false; try { r = work(); } catch (Fail &f) { bad = true; r = f.why == L"stopped" ? L"Stopped. Nothing was changed." : failed + f.why + (f.why.ends_with(L".") ? L"" : L"."); } catch (std::exception &) { bad = true; r = failed + L"out of memory."; }
        std::error_code e; fs::remove_all(workFolder(), e); CoUninitialize(); SetThreadExecutionState(ES_CONTINUOUS); { std::lock_guard g(progress.lock); progress.result = r; progress.bad = bad; progress.finished = true; } progress.busy = false; }).detach();
}
static void step(const wchar_t *say, double from, double to, double part) { progress.done = (ull)(1000 * (from + (to - from) * std::clamp(part, 0., 1.))); progress.say(say, std::to_wstring((int)(progress.done / 10)) + L"%"); }
static vector<BYTE> download(const Asset &a, double to) { step(L"Downloading the update", 0, to, 0); auto b = fetch(a.name, a.size, [&](ull n) { step(L"Downloading the update", 0, to, (double)n / a.size); }); if (b.size() != a.size || sumOf(b) != a.sha) throw Fail{ L"the download is damaged. Try again" }; return b; }
void updateApp(const Update &u, std::function<void(wstring)> ready)      // the new program is checked, then started from the PC: it swaps the file once this one has ended
{
    job([=] { wchar_t t[MAX_PATH]; GetTempPathW(MAX_PATH, t); wstring f = wstring(t) + L"SF3001\\SF3001_new" + std::to_wstring(GetCurrentProcessId()) + L".exe"; auto b = download(u.exe, 1); writeFile(f, b); if (sumFile(f) != u.exe.sha) throw Fail{ L"this PC did not keep the download" }; ready(f); return wstring(L"Restarting..."); }, L"Not updated: ");
}
void updateCard(const wstring &root, DWORD serial, const Update &u)
{
    job([=] {
        rightCard(root, serial); for (auto &n : u.needs) if (sumFile(onDisk(root, n.first)) != n.second) throw Fail{ L"this console has another factory firmware (" + n.first + L")" }; int had = cardBuild(root);
        wstring work = workFolder() + L"\\update", why; std::error_code e; fs::create_directories(work, e); writeFile(work + L"\\firmware.zip", download(u.firmware, .5)); if (!unpack(work + L"\\firmware.zip", work + L"\\in").empty()) throw Fail{ progress.cancel ? L"stopped" : L"the update could not be unpacked" }; wstring in = work + L"\\in\\"; step(L"Checking the update", .5, .6, 0);
        vector<Write> w; ull room = 20u << 20; for (auto &f : u.files) {
            wstring p = onDisk(root, f.path); DeleteFileW((p + L".new").c_str()); if (sumFile(p) == f.sha) continue;      // .new: left by one that was cut off
            vector<BYTE> d;
            if (f.patch.empty()) d = readAll(onDisk(in, f.path)); else { wstring o = sumFile(p) == f.original ? p : p + L".stock"; if (f.patch.find_first_of(L"/\\:") != f.patch.npos || sumFile(o) != f.original) throw Fail{ L"the factory's " + fs::path(p).filename().wstring() + L" is not on this card" }; d = patched(readAll(o), readAll(in + f.patch)); if (!isFile(p + L".stock")) w.push_back({ f.path + L".stock", readAll(o), f.original }); }
            if (d.size() != f.size || sumOf(d) != f.sha) throw Fail{ L"the update is damaged" }; room += 2 * d.size(); w.push_back({ f.path, std::move(d), f.sha }); }
        if (w.empty()) return wstring(L"The console is up to date."); if (!freeEnough(root, room, why)) throw Fail{ why };
        Kept k = readKept(root); bool again = k.state == "open" && (had == k.from || had == k.to);      // cut off last time: what was kept then is the real old version, unless the card was changed since
        if (!again) { fs::remove_all(keptDir(root), e); k = { "open", had, u.build, {} }; } k.to = u.build;
        for (size_t i = 0; i < w.size(); i++) { step(L"Keeping the old version", .6, .75, (double)i / w.size()); auto &p = w[i].path; if (std::any_of(k.files.begin(), k.files.end(), [&](auto &x) { return x.second == p; })) continue; bool there = isFile(onDisk(root, p)); if (there) { wstring to = onDisk(keptDir(root), p); auto d = readAll(onDisk(root, p)); writeFile(to, d); if (sumFile(to, true) != sumOf(d)) throw Fail{ L"the card did not keep what was written to it" }; } k.files.push_back({ there, p }); if (progress.cancel) throw Fail{ L"stopped" }; }
        writeKept(root, k); place(root, serial, w, [](double d) { step(L"Updating the console", .75, 1, d); }); k.state = "done"; writeKept(root, k); return L"Console updated to build " + std::to_wstring(u.build) + L".";
    }, L"Not updated: ");
}
void goBack(const wstring &root, DWORD serial)
{
    job([=] { rightCard(root, serial); Kept k = readKept(root); if (!canGoBack(root, k)) throw Fail{ L"there is no older version on the card" }; vector<Write> w; for (auto &f : k.files) if (f.first) { auto d = readAll(onDisk(keptDir(root), f.second)); if (d.empty()) throw Fail{ L"the older version is not complete" }; string s = sumOf(d); if (sumFile(onDisk(root, f.second)) != s) w.push_back({ f.second, std::move(d), s }); }
        place(root, serial, w, [](double d) { step(L"Going back", 0, 1, d); }); k.state = "back"; writeKept(root, k); return k.from ? L"Back to build " + std::to_wstring(k.from) + L"." : wstring(L"The version before is back."); }, L"Not changed: ");
}
// ---- what nothing on the card uses any more: the same list as release/leftovers.json, test/clean.py compares them. Our own early test files are not here: only the first card ever had them
static const wchar_t *const MENU150 = L"cubegm/rkgame"; static const char *const MENU150SUM = "4d153888a91024b20e93ae2c00afff386bfc90cf12595f1a1a8fa88b5162ba91";      // the older v1.44 looks for games in 000 to 013
static const struct { const wchar_t *path; const char *sha; } factoryFiles[] = {
    { L"chkdsk.exe", "b825e4bb74036156a48f03eff9244091e1fc1cfd4e183062e267a6c091b7e263" },
    { L"Chkdsk.bat", "a9f25897f089afdbac4b41ad608bb45771f096a3d93527b79550aa42f2d9dcd1" },
    { L"bios/bisrv.asd", "f8ff655636b00e8dde152366356a8861879a43fe3686a36f0093e281716cfaad" } };
static const int FACTORY_FOLDERS = 14;      // 000 to 013
static wstring folderName(int i) { wchar_t t[8]; swprintf(t, 8, L"%03d", i); return t; }
static bool isEmptyFolder(const wstring &p)
{
    DWORD a = GetFileAttributesW(p.c_str()); if (a == INVALID_FILE_ATTRIBUTES || !(a & FILE_ATTRIBUTE_DIRECTORY) || a & FILE_ATTRIBUTE_REPARSE_POINT) return false; WIN32_FIND_DATAW d; HANDLE h = FindFirstFileW((p + L"\\*").c_str(), &d); bool any = false; if (h == INVALID_HANDLE_VALUE) return GetLastError() == ERROR_FILE_NOT_FOUND;
    do any = wcscmp(d.cFileName, L".") && wcscmp(d.cFileName, L".."); while (!any && FindNextFileW(h, &d)); DWORD e = GetLastError(); FindClose(h); return !any && e == ERROR_NO_MORE_FILES;
}
bool clutterMaybe(const wstring &root) { if (!isFile(onDisk(root, MENU150))) return false; for (auto &f : factoryFiles) if (isFile(onDisk(root, f.path))) return true; for (int i = 0; i < FACTORY_FOLDERS; i++) if (isEmptyFolder(root + folderName(i))) return true; return false; }
static bool theFactorys(const wstring &root, const wstring &path) { for (auto &f : factoryFiles) if (path == f.path) return sumFile(onDisk(root, path)) == f.sha; return false; }
Clutter findClutter(const wstring &root)
{
    Clutter c; try { if (sumFile(onDisk(root, MENU150)) != MENU150SUM) return c; for (auto &f : factoryFiles) { wstring p = onDisk(root, f.path); WIN32_FILE_ATTRIBUTE_DATA d; if (isFile(p) && GetFileAttributesExW(p.c_str(), GetFileExInfoStandard, &d) && theFactorys(root, f.path)) c.files.push_back({ f.path, (ull)d.nFileSizeHigh << 32 | d.nFileSizeLow }); } } catch (Fail &) { return {}; }
    for (int i = 0; i < FACTORY_FOLDERS; i++) if (isEmptyFolder(root + folderName(i))) c.folders.push_back(folderName(i)); return c;
}
void cleanCard(const wstring &root, DWORD serial, const Clutter &c)
{
    job([=] {
        step(L"Cleaning up", 0, 1, 0); rightCard(root, serial); if (sumFile(onDisk(root, MENU150)) != MENU150SUM) throw Fail{ L"this console has another factory firmware" }; ull freed = 0; size_t at = 0, left = 0;
        for (auto &f : c.files) { wstring p = onDisk(root, f.first); if (theFactorys(root, f.first)) { DWORD a = GetFileAttributesW(p.c_str()); if (a & FILE_ATTRIBUTE_READONLY) SetFileAttributesW(p.c_str(), a & ~FILE_ATTRIBUTE_READONLY); if (!DeleteFileW(p.c_str())) throw Fail{ errorText(GetLastError()) }; freed += f.second; if (f.first == L"bios/bisrv.asd") RemoveDirectoryW((root + L"bios").c_str()); } else left++; step(L"Cleaning up", 0, 1, (double)++at / (c.files.size() + 1)); }
        for (auto &n : c.folders) if (!isEmptyFolder(root + n) || !RemoveDirectoryW((root + n).c_str())) left++;      // RemoveDirectory itself refuses a folder that holds anything
        return (freed ? L"Cleaned up. " + sizeText(freed) + L" more free." : wstring(L"Cleaned up.")) + (left ? L" Some things were left." : L"");
    }, L"Not cleaned up: ");
}
wstring replaceApp(const wstring &target)      // run by the new program, from the PC
{
    wchar_t me[MAX_PATH]; GetModuleFileNameW(nullptr, me, MAX_PATH); wstring n = target + L".new"; try { auto d = readAll(me); if (d.empty()) throw Fail{ L"the new program could not be read" }; writeFile(n, d); if (sumFile(n, true) != sumOf(d)) throw Fail{ L"it could not be written correctly" };
        bool ok = false; for (int i = 0; i < 60 && !(ok = MoveFileExW(n.c_str(), target.c_str(), MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH)); i++) Sleep(250); if (!ok) throw Fail{ errorText(GetLastError()) }; return L"";
    } catch (Fail &f) { DeleteFileW(n.c_str()); return f.why; }
}
