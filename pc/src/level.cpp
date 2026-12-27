// What a file counts as by itself: the console's own rules, from the very same source file
#include "app.h"
#include <cctype>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#pragma warning(disable : 4505 4996 4244 4267)      // helpers only the console uses
static wstring wide(const char *s) { int n = MultiByteToWideChar(CP_UTF8, 0, s, -1, nullptr, 0); wstring w(n ? n - 1 : 0, 0); MultiByteToWideChar(CP_UTF8, 0, s, -1, w.data(), n); return w; }
static FILE *level_open(const char *path) { wstring w = wide(path); if (w.size() >= 240) w = L"\\\\?\\" + w; return _wfsopen(w.c_str(), L"rb", _SH_DENYNO); }
static const char *strcasestr(const char *s, const char *w) { size_t n = strlen(w); for (; *s; s++) if (!_strnicmp(s, w, n)) return s; return nullptr; }
#define strcasecmp _stricmp
static std::string ratings;
#define RATINGS ratings.c_str()
#include "../../port/front/level.h"

std::string utf8(const wstring &w) { int n = WideCharToMultiByte(CP_UTF8, 0, w.c_str(), (int)w.size(), nullptr, 0, nullptr, nullptr); std::string s(n, 0); WideCharToMultiByte(CP_UTF8, 0, w.c_str(), (int)w.size(), s.data(), n, nullptr, nullptr); return s; }
void levelsBegin(const wstring &root) { free(rate_text); free(rate_line); rate_text = nullptr; rate_line = nullptr; rate_systems = -1; ratings = utf8(root + L"retroarch\\menu\\ratings.txt"); }
int levelOwn(const wstring &root, const wstring &path) { std::string full = utf8(path), rel = utf8(path.substr(std::min(root.size(), path.size()))); for (char &c : rel) if (c == '\\') c = '/'; return level_own(full.c_str(), rel.c_str()); }
