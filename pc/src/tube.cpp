// Songs and videos from YouTube, through yt-dlp (github.com/yt-dlp/yt-dlp). It is not part of this program: it is fetched from its own
// releases when it is first needed, with Deno (which it needs for YouTube), checked against the sums published there, and kept on the PC.
#include "app.h"
#include <winrt/Windows.Foundation.h>
#include <winrt/Windows.Foundation.Collections.h>
#include <winrt/Windows.Data.Json.h>
#include <winsock2.h>
#include <ws2tcpip.h>
#include <iphlpapi.h>
#include <netioapi.h>
#include <ras.h>
#include <winhttp.h>
#include <bcrypt.h>
#include <shlobj.h>
#include <shlwapi.h>
#include <algorithm>
#include <filesystem>
#include <fstream>
#include <regex>
#include <thread>
namespace fs = std::filesystem; using namespace winrt::Windows::Data::Json; using std::string; typedef unsigned long long ull;
wstring testTube, testTools; int testVpn = -1;
struct Fail { wstring why; };
struct Tube { string json; wstring id, song, video, title, artist, album; ull songBytes = 0, videoBytes = 0, soundBytes = 0; double seconds = 0; vector<BYTE> cover; };      // song, video: which of the site's versions; video is empty when one file has both

bool tubeAddress(const wstring &t, wstring &link)
{
    static const std::wregex r(LR"((?:^|[/\s.])(?:(music)\.)?(?:youtube\.com/(?:watch/?\?(?:[^\s#]*&)?v=|shorts/|live/|embed/)|youtu\.be/)([A-Za-z0-9_-]{11})(?![A-Za-z0-9_-]))", std::regex::icase); std::wsmatch m; if (t.size() > 3000 || !std::regex_search(t, m, r)) return false;
    link = (m[1].matched || t.find(L"//music.youtube.") != wstring::npos ? L"https://music.youtube.com/watch?v=" : L"https://www.youtube.com/watch?v=") + m[2].str(); return true;      // only the number is taken over, nothing else of what was pasted
}

// ---- is a VPN on? YouTube refuses many of them
static bool isVpn(DWORD index)      // by the kind of connection and its name. VirtualBox, Hyper-V and the like are ordinary network cards to Windows
{
    MIB_IF_ROW2 r = {}; r.InterfaceIndex = index; if (GetIfEntry2(&r) != NO_ERROR) return false; if (r.Type == IF_TYPE_PROP_VIRTUAL || r.Type == IF_TYPE_TUNNEL) return true;
    if (r.Type == IF_TYPE_PPP) { vector<RASCONNW> c(16); c[0].dwSize = sizeof(RASCONNW); DWORD size = (DWORD)(c.size() * sizeof(RASCONNW)), n = 0; if (RasEnumConnectionsW(c.data(), &size, &n) == ERROR_SUCCESS) for (DWORD i = 0; i < n; i++) if (!_wcsicmp(c[i].szDeviceType, RASDT_Vpn)) return true; return false; }      // Windows' own VPN, or a plain dialled line
    for (auto n : { L"vpn", L"tap-", L"tap adapter", L"wireguard", L"wintun", L"tunnel", L"anyconnect", L"fortinet", L"pangp" }) if (StrStrIW(r.Description, n) || StrStrIW(r.Alias, n)) return true; return false;
}
bool vpnOn() { if (testVpn >= 0) return testVpn >= 100 ? isVpn(testVpn - 100) : testVpn > 0; DWORD i = 0; return GetBestInterface(0x08080808, &i) == NO_ERROR && isVpn(i); }      // the way out to the internet. Nothing is sent
// ---- fetching
static void fetch(const wstring &host, const wstring &path, ull most, std::atomic<bool> &cancel, const std::function<void(const BYTE *, DWORD, ull)> &take)
{
    struct H { HINTERNET h; ~H() { if (h) WinHttpCloseHandle(h); } operator HINTERNET() { return h; } }; bool fake = !testTube.empty(); size_t c = testTube.find(L':');
    H s{ WinHttpOpen(L"SF3001", WINHTTP_ACCESS_TYPE_AUTOMATIC_PROXY, nullptr, nullptr, 0) }; WinHttpSetTimeouts(s, 10000, 10000, 20000, 20000); H k{ WinHttpConnect(s, fake ? testTube.substr(0, c).c_str() : host.c_str(), fake ? (INTERNET_PORT)_wtoi(testTube.substr(c + 1).c_str()) : INTERNET_DEFAULT_HTTPS_PORT, 0) };
    H q{ WinHttpOpenRequest(k, L"GET", (fake ? L"/" + host + path : path).c_str(), nullptr, nullptr, nullptr, fake ? 0 : WINHTTP_FLAG_SECURE) }; DWORD no = WINHTTP_DISABLE_COOKIES; WinHttpSetOption(q, WINHTTP_OPTION_DISABLE_FEATURE, &no, sizeof no);      // sent on elsewhere: never from https to http
    DWORD code = 0, n = sizeof code; if (!WinHttpSendRequest(q, nullptr, 0, nullptr, 0, 0, 0) || !WinHttpReceiveResponse(q, nullptr) || !WinHttpQueryHeaders(q, WINHTTP_QUERY_STATUS_CODE | WINHTTP_QUERY_FLAG_NUMBER, nullptr, &code, &n, nullptr)) throw Fail{ host + L" could not be reached" };
    if (code != 200) throw Fail{ host + L" answered " + std::to_wstring(code) }; DWORD size = 0; n = sizeof size; if (!WinHttpQueryHeaders(q, WINHTTP_QUERY_CONTENT_LENGTH | WINHTTP_QUERY_FLAG_NUMBER, nullptr, &size, &n, nullptr)) size = 0;
    vector<BYTE> b(65536); ull all = 0; for (;;) { if (cancel) throw Fail{ L"stopped" }; DWORD got = 0; if (!WinHttpReadData(q, b.data(), (DWORD)b.size(), &got)) throw Fail{ L"the connection broke off" }; if (!got) break; if ((all += got) > most) throw Fail{ L"a file there is too large" }; take(b.data(), got, size); }
    if (size && all != size) throw Fail{ L"the connection broke off" };
}
static vector<BYTE> little(const wstring &host, const wstring &path, std::atomic<bool> &cancel) { vector<BYTE> b; fetch(host, path, 8 << 20, cancel, [&](const BYTE *p, DWORD n, ull) { b.insert(b.end(), p, p + n); }); return b; }
static void large(const wstring &path, const wstring &to, const string &sum, const wchar_t *what, TubeLook &look)      // straight to disk, and only kept when it is what was published
{
    BCRYPT_HASH_HANDLE h = nullptr; BCryptCreateHash(BCRYPT_SHA256_ALG_HANDLE, &h, nullptr, 0, nullptr, 0, 0); std::ofstream f(fs::path(to), std::ios::binary); ull done = 0; look.say(wstring(L"Getting ") + what + L"...");
    try { fetch(L"github.com", path, 400u << 20, look.cancel, [&](const BYTE *p, DWORD n, ull size) { BCryptHashData(h, (PUCHAR)p, n, 0); f.write((const char *)p, n); done += n; if (size) look.part = (double)done / size; }); } catch (...) { BCryptDestroyHash(h); f.close(); DeleteFileW(to.c_str()); throw; }
    BYTE b[32]; BCryptFinishHash(h, b, 32, 0); BCryptDestroyHash(h); f.close(); string s; char t[3]; for (BYTE x : b) snprintf(t, 3, "%02x", x), s += t; if (f.fail() || s != sum) { bool full = f.fail(); DeleteFileW(to.c_str()); throw Fail{ full ? L"this PC's disk is full" : wstring(what) + L" arrived damaged. Try again" }; }
}

// ---- the two programs
static wstring toolFolder() { if (!testTools.empty()) return testTools + L"\\"; PWSTR p = nullptr; wstring s; if (SUCCEEDED(SHGetKnownFolderPath(FOLDERID_LocalAppData, 0, nullptr, &p))) s = p; CoTaskMemFree(p); return s + L"\\SF3001\\tools\\"; }
static bool isFile(const wstring &p) { DWORD a = GetFileAttributesW(p.c_str()); return a != INVALID_FILE_ATTRIBUTES && !(a & FILE_ATTRIBUTE_DIRECTORY); }
bool tubeReady() { wstring t = toolFolder(); return isFile(t + L"yt-dlp.exe") && isFile(t + L"yt-dlp.txt") && isFile(t + L"deno.exe"); }
static string sumIn(const vector<BYTE> &b, const char *name) { string s(b.begin(), b.end()); std::smatch m; if (!std::regex_search(s, m, std::regex(name ? string("(?:^|\\n)([0-9a-fA-F]{64}) [ *]") + name + "\\r?(?:\\n|$)" : string("(?:^|[^0-9a-fA-F])([0-9a-fA-F]{64})(?![0-9a-fA-F])")))) throw Fail{ L"its release is not complete" }; s = m[1]; for (char &c : s) c = (char)tolower(c); return s; }
static void swap(const wstring &from, const wstring &to) { for (int i = 0; ; i++) { if (MoveFileExW(from.c_str(), to.c_str(), MOVEFILE_REPLACE_EXISTING)) return; if (i > 20) { DWORD e = GetLastError(); DeleteFileW(from.c_str()); throw Fail{ errorText(e) }; } Sleep(100); } }
static void getTools(TubeLook &look)
{
    static const wstring YT = L"/yt-dlp/yt-dlp/releases/latest/download/", DENO = L"/denoland/deno/releases/latest/download/deno-x86_64-pc-windows-msvc.zip"; wstring t = toolFolder(), mark = t + L"yt-dlp.txt"; std::error_code e; fs::create_directories(t, e);
    string have; { std::ifstream f{ fs::path(mark) }; f >> have; } bool here = isFile(t + L"yt-dlp.exe") && have.size() == 64; auto age = fs::file_time_type::clock::now() - fs::last_write_time(mark, e); if (e) here = false;
    if (!here || age > std::chrono::hours(20) || age < std::chrono::hours(-1)) try {      // YouTube changes often, and an old yt-dlp stops working: once a day, is there a newer one?
        look.say(L"Looking for a newer yt-dlp..."); string now = sumIn(little(L"github.com", YT + L"SHA2-256SUMS", look.cancel), "yt-dlp\\.exe");
        if (!here || now != have) { large(YT + L"yt-dlp.exe", t + L"yt-dlp.new", now, L"yt-dlp", look); DeleteFileW(mark.c_str()); swap(t + L"yt-dlp.new", t + L"yt-dlp.exe"); }
        std::ofstream(fs::path(mark), std::ios::trunc) << now << "\n";
    } catch (const Fail &) { if (!here || look.cancel) throw; }      // the one that is there will do
    if (!isFile(t + L"deno.exe")) { string sum = sumIn(little(L"github.com", DENO + L".sha256sum", look.cancel), nullptr); wstring zip = t + L"deno.zip", box = t + L"box"; large(DENO, zip, sum, L"Deno", look); look.part = -1; fs::remove_all(box, e); progress.cancel = false; wstring why = unpack(zip, box); DeleteFileW(zip.c_str()); if (why.empty() && !isFile(box + L"\\deno.exe")) why = L"its release is not complete"; if (why.empty()) swap(box + L"\\deno.exe", t + L"deno.exe"); fs::remove_all(box, e); if (!why.empty()) throw Fail{ why }; }
    look.part = -1;
}

// ---- running yt-dlp: no window, nothing of the user's own settings or sign-ins, and gone when we are
static wstring tubeFolder() { return workFolder() + L"-tube"; }
static wstring arg(const wstring &s) { wstring o = L"\""; size_t back = 0; for (wchar_t c : s) { if (c == L'\\') back++; else { if (c == L'"') o.append(back + 1, L'\\'); back = 0; } o += c; } return o.append(back, L'\\') + L"\""; }
static int run(const vector<wstring> &more, std::atomic<bool> &cancel, const std::function<void(const char *, size_t)> &take, string &errors)
{
    wstring t = toolFolder(), box = tubeFolder(), cmd = arg(t + L"yt-dlp.exe"); std::error_code e; fs::create_directories(box, e);
    vector<wstring> all = { L"--ignore-config", L"--no-update", L"--no-playlist", L"--encoding", L"utf-8", L"--color", L"never", L"--no-warnings", L"--cache-dir", t + L"cache", L"--js-runtimes", L"deno:" + t + L"deno.exe", L"--fixup", L"never", L"--socket-timeout", L"20", L"--retries", L"3" }; if (testTube.empty()) all.push_back(L"--no-plugin-dirs"); else all.insert(all.end(), { L"--plugin-dirs", t + L"plugins" }); all.insert(all.end(), more.begin(), more.end()); for (auto &a : all) cmd += L" " + arg(a);
    wstring env; { wchar_t *p = GetEnvironmentStringsW(); for (wchar_t *q = p; *q; q += wcslen(q) + 1) if (_wcsnicmp(q, L"TMP=", 4) && _wcsnicmp(q, L"TEMP=", 5)) env.append(q, wcslen(q) + 1); FreeEnvironmentStringsW(p); env += L"TMP=" + box; env += L'\0'; env += L"TEMP=" + box; env += L'\0'; env += L'\0'; }      // it unpacks itself there, and we clear it away
    SECURITY_ATTRIBUTES sa = { sizeof sa, nullptr, TRUE }; HANDLE r = nullptr, w = nullptr; CreatePipe(&r, &w, &sa, 1 << 20); SetHandleInformation(r, HANDLE_FLAG_INHERIT, 0); wstring ef = box + L"\\errors.txt"; HANDLE er = CreateFileW(ef.c_str(), GENERIC_WRITE, FILE_SHARE_READ | FILE_SHARE_DELETE, &sa, CREATE_ALWAYS, 0, nullptr), in = CreateFileW(L"NUL", GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE, &sa, OPEN_EXISTING, 0, nullptr);
    STARTUPINFOEXW si = {}; si.StartupInfo.cb = sizeof si; si.StartupInfo.dwFlags = STARTF_USESTDHANDLES; si.StartupInfo.hStdInput = in; si.StartupInfo.hStdOutput = w; si.StartupInfo.hStdError = er; HANDLE give[3] = { in, w, er }; SIZE_T n = 0; InitializeProcThreadAttributeList(nullptr, 1, 0, &n); vector<BYTE> list(n); si.lpAttributeList = (LPPROC_THREAD_ATTRIBUTE_LIST)list.data(); InitializeProcThreadAttributeList(si.lpAttributeList, 1, 0, &n); UpdateProcThreadAttribute(si.lpAttributeList, 0, PROC_THREAD_ATTRIBUTE_HANDLE_LIST, give, sizeof give, nullptr, nullptr);
    HANDLE job = CreateJobObjectW(nullptr, nullptr); JOBOBJECT_EXTENDED_LIMIT_INFORMATION li = {}; li.BasicLimitInformation.LimitFlags = JOB_OBJECT_LIMIT_KILL_ON_JOB_CLOSE; SetInformationJobObject(job, JobObjectExtendedLimitInformation, &li, sizeof li); PROCESS_INFORMATION pi = {};
    BOOL ok = CreateProcessW((t + L"yt-dlp.exe").c_str(), cmd.data(), nullptr, nullptr, TRUE, CREATE_NO_WINDOW | CREATE_SUSPENDED | CREATE_UNICODE_ENVIRONMENT | EXTENDED_STARTUPINFO_PRESENT, env.data(), box.c_str(), &si.StartupInfo, &pi); DWORD err = GetLastError(); DeleteProcThreadAttributeList(si.lpAttributeList); CloseHandle(w); CloseHandle(er); CloseHandle(in);
    if (!ok) { CloseHandle(r); CloseHandle(job); throw Fail{ L"yt-dlp could not be started: " + errorText(err) }; } AssignProcessToJobObject(job, pi.hProcess); ResumeThread(pi.hThread);
    vector<char> b(1 << 16); ULONGLONG quiet = GetTickCount64(); bool stuck = false; for (;;) {
        DWORD have = 0, got = 0; if (cancel) break; if (!PeekNamedPipe(r, nullptr, 0, nullptr, &have, nullptr)) break; if (have) { if (!ReadFile(r, b.data(), std::min<DWORD>(have, (DWORD)b.size()), &got, nullptr)) break; take(b.data(), got); quiet = GetTickCount64(); continue; }
        if (WaitForSingleObject(pi.hProcess, 40) == WAIT_OBJECT_0) { if (!PeekNamedPipe(r, nullptr, 0, nullptr, &have, nullptr) || !have) break; } if (GetTickCount64() - quiet > 180000) { stuck = true; break; } }
    DWORD code = 1; if (!cancel && !stuck) { WaitForSingleObject(pi.hProcess, 10000); GetExitCodeProcess(pi.hProcess, &code); } CloseHandle(job); WaitForSingleObject(pi.hProcess, 5000); CloseHandle(r); CloseHandle(pi.hThread); CloseHandle(pi.hProcess);
    { std::ifstream f(fs::path(ef), std::ios::binary); errors.assign(std::istreambuf_iterator<char>(f), {}); } if (cancel) throw Fail{ L"stopped" }; if (stuck) throw Fail{ L"YouTube does not answer" }; return (int)code;
}
static wstring reason(const string &errors)      // what yt-dlp says, short
{
    size_t i = errors.rfind("ERROR:"); if (i == string::npos) return L"yt-dlp could not open it"; string s = errors.substr(i + 6, errors.find_first_of("\r\n", i) - i - 6); auto has = [&](const char *w) { return StrStrIA(s.c_str(), w) != nullptr; };
    if (has("not a bot")) return vpnOn() ? L"YouTube refuses this VPN. Turn it off and try again" : L"YouTube asks this PC to sign in, to show it is not a bot. This app cannot do that. Try again later"; if (has("confirm your age") || has("age-restricted") || has("inappropriate for some users")) return L"this video is only for signed-in adults"; if (has("private video")) return L"this video is private"; if (has("members-only") || has("join this channel")) return L"this video is only for the channel's members"; if (has("429") || has("rate-limited")) return vpnOn() ? L"YouTube has had too many requests from this VPN. Turn it off and try again" : L"YouTube has had too many requests from here. Try again later";
    if (has("not available in your country") || has("blocked it in your country")) return L"this video is not available in your country"; if (has("DRM")) return L"this video is copy protected"; if (has("video unavailable") || has("video is not available") || has("has been removed") || has("no longer available")) return L"this video is not available"; if (has("getaddrinfo") || has("urlopen error") || has("timed out") || has("Unable to download webpage")) return L"YouTube could not be reached";
    static const std::regex tag(R"(^\s*(\[[^\]]*\]\s*)?([A-Za-z0-9_-]{11}:\s*)?)"); s = std::regex_replace(s, tag, "", std::regex_constants::format_first_only); if (size_t p = s.find(". "); p != string::npos) s.resize(p); wstring w(winrt::to_hstring(s)); if (w.size() > 140) w = w.substr(0, 140) + L"..."; while (!w.empty() && (w.back() == L'.' || w.back() == L' ')) w.pop_back(); return w.empty() ? L"yt-dlp could not open it" : w;
}

// ---- looking up
static wstring str(const JsonObject &o, const wchar_t *k) { auto v = o.TryLookup(k); return v && v.ValueType() == JsonValueType::String ? wstring(v.GetString()) : L""; }
static double nr(const JsonObject &o, const wchar_t *k, double none = 0) { auto v = o.TryLookup(k); return v && v.ValueType() == JsonValueType::Number ? v.GetNumber() : none; }
static bool yes(const JsonObject &o, const wchar_t *k) { auto v = o.TryLookup(k); return v && v.ValueType() == JsonValueType::Boolean && v.GetBoolean(); }
static wstring trim(wstring s) { size_t a = s.find_first_not_of(L" \t\r\n"), b = s.find_last_not_of(L" \t\r\n"); return a == wstring::npos ? L"" : s.substr(a, b - a + 1); }
static void names(const JsonObject &o, Tube &t)      // YouTube knows artist and title of some songs. Else "Artist - Title (Official Video)"
{
    wstring full = str(o, L"title"); t.album = str(o, L"album"); wstring track = str(o, L"track"), artist; if (auto v = o.TryLookup(L"artists"); v && v.ValueType() == JsonValueType::Array) for (auto &&a : v.GetArray()) if (a.ValueType() == JsonValueType::String) artist += (artist.empty() ? L"" : L", ") + wstring(a.GetString()); if (artist.empty()) artist = str(o, L"artist");
    if (!track.empty()) { t.title = track; t.artist = artist; } else {
        static const std::wregex extra(LR"(\s*[\(\[][^\)\]]*\b(official|lyrics?|visuali[sz]er|music video|audio|hd|hq|4k)\b[^\)\]]*[\)\]])", std::regex::icase); wstring s = trim(std::regex_replace(full, extra, L"")); if (s.empty()) s = full; size_t cut = wstring::npos, wide = 0; for (auto d : { L" - ", L" \u2013 ", L" \u2014 " }) if (size_t i = s.find(d); i != wstring::npos && i < cut) cut = i, wide = 3;
        if (cut != wstring::npos && cut && cut + wide < s.size()) { t.artist = trim(s.substr(0, cut)); t.title = trim(s.substr(cut + wide)); } else { t.title = s; t.artist = !artist.empty() ? artist : str(o, L"channel"); if (t.artist.ends_with(L" - Topic")) t.artist.resize(t.artist.size() - 8); } }
    if (t.title.empty()) t.title = full.empty() ? L"YouTube" : full;
}
static void versions(const JsonObject &o, Tube &t, int &w, int &h)      // H.264 and AAC, no larger than the screen: what the console's video chip plays
{
    auto l = o.TryLookup(L"formats"); if (!l || l.ValueType() != JsonValueType::Array) return; double bestV = -1e18, bestA = -1e18, bestB = -1e18; wstring both; ull bothBytes = 0; int bw = 0, bh = 0; static const std::wregex plain(L"[A-Za-z0-9_.-]{1,40}");
    for (auto &&v : l.GetArray()) {
        auto f = v.GetObject(); wstring id = str(f, L"format_id"), vc = str(f, L"vcodec"), ac = str(f, L"acodec"); if (yes(f, L"has_drm") || !std::regex_match(id, plain)) continue; bool sound = ac.starts_with(L"mp4a"), picture = vc.starts_with(L"avc1"); int fw = (int)nr(f, L"width"), fh = (int)nr(f, L"height"); double rate = nr(f, L"tbr");
        double size = nr(f, L"filesize"); if (size <= 0) size = nr(f, L"filesize_approx"); if (size <= 0) size = rate * 125 * t.seconds; bool fits = fh > 0 && std::max(fw, fh) <= 960 && std::min(fw ? fw : fh, fh) <= 580; bool stream = !str(f, L"protocol").starts_with(L"http") || str(f, L"protocol").find(L"segments") != wstring::npos; double score = fh * 1e4 + rate - (nr(f, L"fps") > 31 ? 5e3 : 0) - (stream ? 1e8 : 0), pref = nr(f, L"language_preference", -1) * 1e5 - (stream ? 1e8 : 0);      // a whole file rather than a stream in pieces
        if (sound && vc == L"none") { double a = pref + rate - (id.find(L"drc") != wstring::npos ? 5e4 : 0); if (a > bestA) { bestA = a; t.song = id; t.soundBytes = (ull)size; } }      // the original voices, not a translation
        else if (picture && ac == L"none" && fits) { if (score > bestV) { bestV = score; t.video = id; t.videoBytes = (ull)size; w = fw; h = fh; } } else if (picture && sound && fits && score + pref > bestB) { bestB = score + pref; both = id; bothBytes = (ull)size; bw = fw; bh = fh; } }
    if (!both.empty() && (t.song.empty() || t.video.empty())) { if (t.song.empty()) t.soundBytes = bothBytes; else if (t.video.empty()) { t.video = both; t.videoBytes = bothBytes; w = bw; h = bh; return; } t.song = both; t.video.clear(); t.videoBytes = bothBytes; w = bw; h = bh; } else if (t.song.empty() || t.video.empty()) t.videoBytes = 0;
}
static bool picture(const wstring &host, const wstring &path, std::atomic<bool> &cancel, vector<BYTE> &cover)
{
    try { auto b = little(host, path, cancel); Raster r; if (!decodePicture(b, r, 0, 0) || r.w < 200) return false; int bar = r.h / 8; if (r.w * 3 == r.h * 4 && bar) {      // 4:3 with a wide picture in it: black above and below
            auto dark = [&](int y0, int y1) { ull s = 0; for (size_t i = (size_t)y0 * r.w * 3, e = (size_t)y1 * r.w * 3; i < e; i++) s += r.bgr[i]; return s / ((ull)(y1 - y0) * r.w * 3) < 10; }; if (dark(0, bar - 2) && dark(r.h - bar + 2, r.h)) { r.bgr.erase(r.bgr.begin(), r.bgr.begin() + (size_t)bar * r.w * 3); r.h -= bar * 2; r.bgr.resize((size_t)r.w * r.h * 3); } }
        return coverOfRaster(r, cover).empty(); } catch (const Fail &) { if (cancel) throw; return false; }
}
static void findCover(const JsonObject &o, Tube &t, std::atomic<bool> &cancel)      // a square one when there is one, else the middle of the widest
{
    static const std::wregex good(LR"(https://((?:[a-z0-9-]+\.)*(?:googleusercontent|ggpht|ytimg)\.com)(/[^\s#]*))"); std::wsmatch m; if (auto l = o.TryLookup(L"thumbnails"); l && l.ValueType() == JsonValueType::Array) { wstring best; double wide = 200; for (auto &&v : l.GetArray()) { auto q = v.GetObject(); double w = nr(q, L"width"), h = nr(q, L"height"); if (w == h && w > wide) { wide = w; best = str(q, L"url"); } } if (std::regex_match(best, m, good) && picture(m[1], m[2], cancel, t.cover)) return; }
    for (auto n : { L"maxresdefault", L"hq720", L"sddefault", L"hqdefault" }) if (picture(L"i.ytimg.com", L"/vi/" + t.id + L"/" + n + L".jpg", cancel, t.cover)) return;
}
TubeFacts lookUpTube(const wstring &link, TubeLook &look)
{
    TubeFacts f; try {
        getTools(look); look.say(L"Looking it up..."); auto t = std::make_shared<Tube>(); t->id = link.substr(link.size() - 11); string errors; wstring url = testTube.empty() ? link : L"http://" + testTube + L"/watch?v=" + t->id;
        int code = run({ L"-J", L"--", url }, look.cancel, [&](const char *p, size_t n) { if (t->json.size() < 60u << 20) t->json.append(p, n); }, errors); JsonObject o{ nullptr }; if (code || !JsonObject::TryParse(winrt::to_hstring(t->json), o)) throw Fail{ reason(errors) };
        wstring live = str(o, L"live_status"); if (live == L"is_live" || live == L"is_upcoming") throw Fail{ L"this is a live broadcast. Try again when it is over" }; t->seconds = nr(o, L"duration"); names(o, *t); versions(o, *t, f.w, f.h); if (t->song.empty() && t->video.empty()) throw Fail{ L"YouTube offers no version of this that the console can play" };
        findCover(o, *t, look.cancel); f.full = str(o, L"title"); if (f.full.empty()) f.full = t->title; f.title = t->title; f.artist = t->artist; f.seconds = t->seconds; f.adult = nr(o, L"age_limit") >= 18; f.cover = t->cover; f.song = t->song.empty() ? 0 : std::max(1ull, (ull)(t->seconds * (int)SONG_RATE * 125)); f.film = t->videoBytes ? t->videoBytes + (t->video.empty() || t->song.empty() ? 0 : t->soundBytes) : 0; f.load = t->soundBytes; f.tube = t;
    } catch (const Fail &x) { f.error = x.why; } catch (...) { f.error = L"YouTube gave an answer this program does not understand"; } std::error_code e; fs::remove_all(tubeFolder(), e); return f;
}
wstring makeTube(Tube &t, bool song, const wstring &to, bool inside, const Part &part)      // inside: the picture goes into the song, for a console that does not look beside it
{
    wstring box = tubeFolder(), why; std::error_code e; try {
        fs::remove_all(box, e); fs::create_directories(box, e); { std::ofstream o(fs::path(box + L"\\info.json"), std::ios::binary); o.write(t.json.data(), t.json.size()); o.close(); if (o.fail()) throw Fail{ L"this PC's disk is full" }; }
        vector<wstring> want; if (song) want = { t.song }; else { if (!t.video.empty()) want.push_back(t.video); if (!t.song.empty()) want.push_back(t.song); } wstring pick; for (auto &w : want) pick += (pick.empty() ? L"" : L",") + w; double all = (double)std::max(1ull, song ? t.soundBytes : t.videoBytes + (want.size() > 1 ? t.soundBytes : 0)), before = 0, last = 0, share = song ? .7 : .92; string line, errors;
        int code = run({ L"--load-info-json", box + L"\\info.json", L"-f", pick, L"-o", L"%(format_id)s.%(ext)s", L"-P", box, L"--quiet", L"--progress", L"--newline", L"--progress-template", L"download:SF %(progress.downloaded_bytes)s" }, progress.cancel, [&](const char *p, size_t n) { for (; n--; p++) if (*p != '\n' && *p != '\r') line += *p; else { double d; if (sscanf_s(line.c_str(), "SF %lf", &d) == 1) { if (d < last) before += last; last = d; part(std::min(1., (before + last) / all) * share); } line.clear(); } }, errors);
        vector<wstring> got; for (auto &w : want) for (fs::directory_iterator i(box, e), end; !e && i != end; i.increment(e)) if (i->path().stem().wstring() == w && i->path().extension() != L".part") { got.push_back(i->path().wstring()); break; } if (code || got.size() != want.size()) throw Fail{ reason(errors) };
        Part rest = [&](double d) { part(share + d * (1 - share)); }; if (song) { why = makeSong(got[0], to, rest, SONG_RATE); if (why.empty()) nameSong(to, t.title, t.artist, t.album, inside ? t.cover : vector<BYTE>()); } else if (got.size() > 1) why = joinFilm(got[0], got[1], to, rest); else if (!MoveFileExW(got[0].c_str(), to.c_str(), MOVEFILE_REPLACE_EXISTING | MOVEFILE_COPY_ALLOWED)) why = errorText(GetLastError());
        if (why.empty() && t.seconds > 0) { double s = song ? songFacts(to).seconds : filmFacts(to).seconds; if (fabs(s - t.seconds) > std::max(3., t.seconds * .02)) why = L"it did not arrive whole. Try again"; }
    } catch (const Fail &x) { why = x.why; } catch (...) { why = L"it could not be converted"; } fs::remove_all(box, e); return why;
}
