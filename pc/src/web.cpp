// Pools from e621 and e926. One request a second, every picture checked, the pool's own order.
#include "app.h"
#include <winrt/Windows.Foundation.h>
#include <winrt/Windows.Foundation.Collections.h>
#include <winrt/Windows.Data.Json.h>
#include <winhttp.h>
#include <bcrypt.h>
#include <algorithm>
#include <regex>
#include <thread>
using namespace winrt::Windows::Data::Json; using std::string; wstring testSite;
struct Page { int number, id, w, h; wstring rating, file, md5, ext, posted, description; unsigned long long bytes; vector<wstring> tags, sources; wstring text; };
struct Left { int number, id; wstring why; };
struct Pool { wstring host, title, category, description, updated; int number; vector<Page> pages; vector<Left> left; };
struct Stop { wstring why; };
static const wchar_t *const MINORS[] = { L"young", L"cub", L"child", L"toddler", L"baby", L"infant", L"underage", L"loli", L"shota" };

bool poolAddress(const wstring &t, wstring &host, int &n) { static const std::wregex r(LR"((?:^|[/\s.])(e621|e926)\.net/pools/(\d{1,8})(?!\d))", std::regex::icase); std::wsmatch m; if (t.size() > 3000 || !std::regex_search(t, m, r)) return false; host = m[1].str() + L".net"; CharLowerBuffW(host.data(), (DWORD)host.size()); n = _wtoi(m[2].str().c_str()); return n > 0; }
static ULONGLONG lastAsk; static std::mutex askLock;
static void rest(DWORD ms, std::atomic<bool> &cancel) { for (ULONGLONG to = GetTickCount64() + ms; GetTickCount64() < to; Sleep(20)) if (cancel) throw Stop{ L"stopped" }; if (cancel) throw Stop{ L"stopped" }; }
static vector<BYTE> get(const wstring &host, const wstring &path, std::atomic<bool> &cancel)
{
    wstring why; for (int attempt = 0; attempt < 5; attempt++) {
        { std::unique_lock g(askLock); ULONGLONG t = GetTickCount64(); DWORD w = lastAsk + 1000 > t ? (DWORD)(lastAsk + 1000 - t) : 0; lastAsk = t + w; g.unlock(); rest(w, cancel); }
        struct H { HINTERNET h; ~H() { if (h) WinHttpCloseHandle(h); } operator HINTERNET() { return h; } }; H s{ WinHttpOpen(L"SF3001/1.1 (personal offline comic reader)", WINHTTP_ACCESS_TYPE_AUTOMATIC_PROXY, nullptr, nullptr, 0) }; WinHttpSetTimeouts(s, 15000, 15000, 30000, 30000); bool fake = !testSite.empty(); size_t c = testSite.find(L':');
        H k{ WinHttpConnect(s, fake ? testSite.substr(0, c).c_str() : host.c_str(), fake ? (INTERNET_PORT)_wtoi(testSite.substr(c + 1).c_str()) : INTERNET_DEFAULT_HTTPS_PORT, 0) }; H q{ WinHttpOpenRequest(k, L"GET", (fake ? L"/" + host + path : path).c_str(), nullptr, nullptr, nullptr, fake ? 0 : WINHTTP_FLAG_SECURE) }; DWORD no = WINHTTP_DISABLE_COOKIES | WINHTTP_DISABLE_REDIRECTS; WinHttpSetOption(q, WINHTTP_OPTION_DISABLE_FEATURE, &no, sizeof no);
        DWORD code = 0, n = sizeof code; if (WinHttpSendRequest(q, nullptr, 0, nullptr, 0, 0, 0) && WinHttpReceiveResponse(q, nullptr) && WinHttpQueryHeaders(q, WINHTTP_QUERY_STATUS_CODE | WINHTTP_QUERY_FLAG_NUMBER, nullptr, &code, &n, nullptr)) {
            if (code == 200) { vector<BYTE> b; bool ok = true; for (;;) { if (cancel) throw Stop{ L"stopped" }; size_t at = b.size(); b.resize(at + 65536); DWORD got = 0; if (!WinHttpReadData(q, b.data() + at, 65536, &got)) { ok = false; break; } b.resize(at + got); if (!got) break; if (b.size() > 400u << 20) throw Stop{ L"a file there is far too large" }; } if (ok) return b; why = L"the connection broke off"; }
            else if (code == 404) throw Stop{ L"there is no such pool on the site" }; else if (code == 401 || code == 403) throw Stop{ L"the site refused the request" }; else why = L"the site answered " + std::to_wstring(code);
        } else why = L"this PC could not reach the site";
        if (attempt < 4) rest(1000u << attempt, cancel);
    }
    throw Stop{ why };
}
static wstring enc(const wstring &w) { wstring s; wchar_t b[4]; for (BYTE c : winrt::to_string(w)) if (isalnum(c) || c == '-' || c == '_' || c == '.' || c == '~') s += (wchar_t)c; else { swprintf(b, 4, L"%%%02X", c); s += b; } return s; }
static JsonValue json(const vector<BYTE> &b) { JsonValue v{ nullptr }; if (!JsonValue::TryParse(winrt::to_hstring(std::string_view((const char *)b.data(), b.size())), v)) throw Stop{ L"the site gave an answer this program does not understand" }; return v; }
static wstring str(const JsonObject &o, const wchar_t *k) { auto v = o.TryLookup(k); return v && v.ValueType() == JsonValueType::String ? wstring(v.GetString()) : L""; }
static double nr(const JsonObject &o, const wchar_t *k) { auto v = o.TryLookup(k); return v && v.ValueType() == JsonValueType::Number ? v.GetNumber() : 0; }
static wstring plain(wstring s)      // the site's own markup out of a description
{
    static const std::wregex a(LR"(\[/?(b|i|u|s|o|sup|sub|quote|code|spoiler|color|section)([=,][^\]]*)?\])"), b(LR"(\[\[([^\]|]*\|)?([^\]]*)\]\])"), c(LR"x("([^"]+)":\S+)x"); s = std::regex_replace(s, a, L""); s = std::regex_replace(s, b, L"$2"); s = std::regex_replace(s, c, L"$1"); std::erase(s, L'\r'); size_t x = s.find_first_not_of(L" \n\t"), y = s.find_last_not_of(L" \n\t"); return x == wstring::npos ? L"" : s.substr(x, y - x + 1);
}
static wstring spaced(wstring t) { for (auto e : { L"_(artist)", L"_(character)", L"_(copyright)", L"_(species)" }) if (t.ends_with(e)) { t.resize(t.size() - wcslen(e)); break; } std::replace(t.begin(), t.end(), L'_', L' '); return t; }
static wstring md5(const vector<BYTE> &b) { BYTE h[16]; BCryptHash(BCRYPT_MD5_ALG_HANDLE, nullptr, 0, (PUCHAR)b.data(), (ULONG)b.size(), h, 16); wstring s; wchar_t t[4]; for (BYTE x : h) { swprintf(t, 4, L"%02x", x); s += t; } return s; }
static wstring ratingName(const wstring &r) { return r == L"s" ? L"safe" : r == L"q" ? L"questionable" : r == L"e" ? L"explicit" : r; }

PoolFacts lookUpPool(const wstring &host, int number, std::atomic<bool> &cancel)
{
    PoolFacts f; try {
        auto pool = std::make_shared<Pool>(); pool->host = host; pool->number = number; auto o = json(get(host, L"/pools/" + std::to_wstring(number) + L".json", cancel)).GetObject(); pool->title = str(o, L"name"); std::replace(pool->title.begin(), pool->title.end(), L'_', L' '); pool->category = str(o, L"category"); pool->description = plain(str(o, L"description")); pool->updated = str(o, L"updated_at");
        std::map<int, JsonObject> posts; for (int page = 1; page < 40; page++) { auto v = json(get(host, L"/posts.json?tags=pool%3A" + std::to_wstring(number) + L"%20status%3Aany&limit=320&page=" + std::to_wstring(page), cancel)); auto l = v.ValueType() == JsonValueType::Array ? v.GetArray() : v.GetObject().GetNamedArray(L"posts"); for (auto &&p : l) { auto q = p.GetObject(); posts.insert_or_assign((int)nr(q, L"id"), q); } if (l.Size() < 320) break; }
        int n = 0; for (auto &&v : o.GetNamedArray(L"post_ids")) {      // the pool's own list is the reading order
            int id = (int)v.GetNumber(); n++; auto it = posts.find(id); if (it == posts.end()) { pool->left.push_back({ n, id, L"not visible without signing in, or removed" }); continue; } auto &p = it->second; Page g{}; g.number = n; g.id = id; wstring r = str(p, L"rating"); g.rating = ratingName(r); for (auto &&t : p.GetNamedArray(L"tags")) g.tags.push_back(wstring(t.GetString()));
            if (r != L"s") for (auto m : MINORS) if (std::find(g.tags.begin(), g.tags.end(), m) != g.tags.end()) throw Stop{ L"this pool has sexual or suggestive pages tagged as showing minors. It will not be downloaded" };
            auto files = p.GetNamedObject(L"files"), m = files.GetNamedObject(L"meta"), w = files.GetNamedObject(L"original"); g.file = str(w, L"url"); g.ext = str(m, L"ext"); g.md5 = str(m, L"md5"); g.bytes = (unsigned long long)nr(m, L"size"); g.w = (int)nr(w, L"width"); g.h = (int)nr(w, L"height"); bool pic = g.ext == L"jpg" || g.ext == L"jpeg" || g.ext == L"png" || g.ext == L"gif" || g.ext == L"webp";
            if (g.file.empty() || !pic) { pool->left.push_back({ n, id, !g.file.empty() ? L"a " + g.ext + L" file, not a picture" : p.GetNamedObject(L"flags").GetNamedBoolean(L"deleted", false) ? L"removed from the site" : L"only for signed-in members" }); continue; }
            g.posted = str(p, L"created_at"); g.description = plain(str(p, L"description")); for (auto &&s : p.GetNamedArray(L"sources")) g.sources.push_back(wstring(s.GetString())); f.bytes += g.bytes; f.ratings[g.rating]++; pool->pages.push_back(std::move(g)); }
        if (pool->pages.empty()) throw Stop{ L"there is nothing in this pool that can go into a comic" }; f.title = pool->title; f.pages = (int)pool->pages.size(); f.left = (int)pool->left.size(); f.pool = pool;
    } catch (const Stop &s) { f.error = s.why; } catch (...) { f.error = L"the site gave an answer this program does not understand"; } return f;
}
wstring makePool(Pool &p, const wstring &to, int widest, const Part &part, wstring &note)
{
    try {
        std::set<wstring> names; for (auto &g : p.pages) for (auto &t : g.tags) names.insert(t); std::map<wstring, int> group; vector<wstring> ask; auto flush = [&] { if (ask.empty()) return; wstring q; for (auto &t : ask) q += (q.empty() ? L"" : L",") + t; auto v = json(get(p.host, L"/tags.json?limit=320&search%5Bname%5D=" + enc(q), progress.cancel)); if (v.ValueType() == JsonValueType::Array) for (auto &&t : v.GetArray()) group[str(t.GetObject(), L"name")] = (int)nr(t.GetObject(), L"category"); ask.clear(); };      // which tag is an artist, a character, a species...
        progress.say(L"Downloading   " + p.title, L"Reading the tags"); for (auto &t : names) { if (t.find(L',') != wstring::npos) continue; ask.push_back(t); if (ask.size() == 80) flush(); } flush();
        ComicFile f; if (!f.open(to, widest)) return L"this PC's disk is full"; int n = 0;
        for (auto &g : p.pages) {
            progress.say(L"Downloading   " + p.title, L"Page " + std::to_wstring(n + 1) + L" of " + std::to_wstring(p.pages.size())); static const std::wregex r(LR"(https://((?:[a-z0-9-]+\.)?(?:e621|e926)\.net)(/[^\s#]*))"); std::wsmatch m; if (!std::regex_match(g.file, m, r)) return L"the site gave an unexpected picture address";
            auto b = get(m[1].str(), m[2].str(), progress.cancel); if (md5(b) != g.md5) return L"page " + std::to_wstring(g.number) + L" arrived damaged. Try again"; wstring e = f.add(b, g.rating, &g.text); if (!e.empty()) return e + L" (page " + std::to_wstring(g.number) + L")"; part((double)++n / p.pages.size()); }
        static const wchar_t *const groups[] = { L"general", L"artist", L"contributor", L"copyright", L"character", L"species", L"invalid", L"meta", L"lore" }; static const std::set<wstring> notArtists = { L"conditional_dnp", L"avoid_posting", L"unknown_artist", L"sound_warning", L"epilepsy_warning", L"third-party_edit" };
        std::map<wstring, vector<wstring>> byGroup; for (auto &t : names) { auto i = group.find(t); int c = i == group.end() ? 0 : i->second; byGroup[c >= 0 && c < 9 ? groups[c] : L"general"].push_back(t); } vector<std::pair<int, wstring>> artists; for (auto &t : byGroup[L"artist"]) if (!notArtists.count(t)) { int c = 0; for (auto &g : p.pages) c += std::find(g.tags.begin(), g.tags.end(), t) != g.tags.end(); artists.push_back({ -c, t }); } std::stable_sort(artists.begin(), artists.end(), [](auto &a, auto &b) { return a.first < b.first; });
        ComicInfo i; i.title = p.title; i.source = L"https://" + p.host + L"/pools/" + std::to_wstring(p.number); i.description = p.description; i.pool = p.number; for (auto &a : artists) i.artists.push_back(spaced(a.second)); for (auto g : { L"artist", L"character", L"copyright", L"species" }) for (auto &t : byGroup[g]) i.keywords.push_back(spaced(t)); for (auto &g : p.pages) i.ratings[g.rating]++; for (auto r : { L"safe", L"questionable", L"explicit" }) if (i.ratings.count(r)) i.rating = r;      // the strongest page counts
        auto S = [](const wstring &s) { return JsonValue::CreateStringValue(s); }; auto N = [](double d) { return JsonValue::CreateNumberValue(d); }; auto L = [&](const vector<wstring> &v) { JsonArray a; for (auto &s : v) a.Append(S(s)); return a; }; JsonObject o, rs, ts; JsonArray ps, ls; for (auto &[k, v] : i.ratings) rs.Insert(k, N(v)); for (auto &[k, v] : byGroup) if (!v.empty()) ts.Insert(k, L(v));
        for (auto &g : p.pages) { JsonObject q; q.Insert(L"number", N(g.number)); q.Insert(L"post", N(g.id)); q.Insert(L"rating", S(g.rating)); q.Insert(L"url", S(L"https://" + p.host + L"/posts/" + std::to_wstring(g.id))); q.Insert(L"file", S(g.file)); q.Insert(L"md5", S(g.md5)); q.Insert(L"ext", S(g.ext)); q.Insert(L"bytes", N((double)g.bytes)); q.Insert(L"width", N(g.w)); q.Insert(L"height", N(g.h)); q.Insert(L"posted", S(g.posted)); q.Insert(L"sources", L(g.sources)); q.Insert(L"description", S(g.description)); q.Insert(L"tags", L(g.tags)); q.Insert(L"text", S(g.text)); ps.Append(q); }
        for (auto &x : p.left) { JsonObject q; q.Insert(L"number", N(x.number)); q.Insert(L"post", N(x.id)); q.Insert(L"why", S(x.why)); ls.Append(q); } SYSTEMTIME t; GetSystemTime(&t); wchar_t made[40]; swprintf(made, 40, L"%04d-%02d-%02dT%02d:%02d:%02d+00:00", t.wYear, t.wMonth, t.wDay, t.wHour, t.wMinute, t.wSecond);
        o.Insert(L"title", S(p.title)); o.Insert(L"artists", L(i.artists)); o.Insert(L"rating", S(i.rating)); o.Insert(L"ratings", rs); o.Insert(L"source", S(i.source)); o.Insert(L"pool", N(p.number)); o.Insert(L"kind", S(p.category)); o.Insert(L"description", S(p.description)); o.Insert(L"updated", S(p.updated)); o.Insert(L"made", S(made)); o.Insert(L"tags", ts); o.Insert(L"left_out", ls); o.Insert(L"pages", ps); i.json = winrt::to_string(o.Stringify());
        if (!f.finish(i)) return L"this PC's disk is full"; note = std::to_wstring(p.pages.size()) + (p.pages.size() == 1 ? L" page, " : L" pages, ") + i.rating + L"."; if (!p.left.empty()) note += L" " + std::to_wstring(p.left.size()) + L" left out (hidden, or not pictures)."; return L"";
    } catch (const Stop &s) { return s.why; } catch (...) { return L"the site gave an answer this program does not understand"; }
}
