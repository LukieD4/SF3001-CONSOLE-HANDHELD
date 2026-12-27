// Making books smaller: only the pictures inside a PDF or an EPUB are made again, everything else is copied as it is.
#include "app.h"
#include <winrt/Windows.Foundation.h>
#include <winrt/Windows.Storage.h>
#include <winrt/Windows.Storage.Streams.h>
#include <winrt/Windows.Data.Pdf.h>
#include <shcore.h>
#include <algorithm>
#include <filesystem>
#include <fstream>
#include <stdexcept>
using std::string; typedef vector<BYTE> Bytes; typedef unsigned long long ull; namespace fs = std::filesystem;
struct Odd : std::runtime_error { using std::runtime_error::runtime_error; };      // something in the file is not as it should be: hands off

// ---- unpacking (deflate) and the check sum of zip files
static Bytes inflate(const BYTE *d, size_t n, size_t most)
{
    size_t p = 0; unsigned hold = 0; int have = 0; Bytes o; auto bits = [&](int c) { while (have < c) { if (p >= n) throw Odd("short"); hold |= (unsigned)d[p++] << have; have += 8; } unsigned v = hold & ((1u << c) - 1); hold >>= c; have -= c; return (int)v; };
    struct Tree { short count[16] = {}, sym[320] = {}; void make(const BYTE *l, int k) { std::fill(count, count + 16, (short)0); for (int i = 0; i < k; i++) count[l[i]]++; count[0] = 0; short at[16] = {}; for (int i = 1; i < 15; i++) at[i + 1] = at[i] + count[i]; for (int i = 0; i < k; i++) if (l[i]) sym[at[l[i]]++] = (short)i; } };
    auto next = [&](const Tree &t) { int code = 0, first = 0, at = 0; for (int l = 1; l < 16; l++) { code |= bits(1); int c = t.count[l]; if (code - c < first) return (int)t.sym[at + code - first]; at += c; first = (first + c) << 1; code <<= 1; } throw Odd("code"); };
    static const short LB[] = { 3,4,5,6,7,8,9,10,11,13,15,17,19,23,27,31,35,43,51,59,67,83,99,115,131,163,195,227,258 }, LX[] = { 0,0,0,0,0,0,0,0,1,1,1,1,2,2,2,2,3,3,3,3,4,4,4,4,5,5,5,5,0 }, DB[] = { 1,2,3,4,5,7,9,13,17,25,33,49,65,97,129,193,257,385,513,769,1025,1537,2049,3073,4097,6145,8193,12289,16385,24577 }, DX[] = { 0,0,0,0,1,1,2,2,3,3,4,4,5,5,6,6,7,7,8,8,9,9,10,10,11,11,12,12,13,13 };
    for (int last = 0; !last; ) {
        last = bits(1); int kind = bits(2); Tree a, b; if (kind == 3) throw Odd("block");
        if (!kind) { hold = 0; have = 0; if (p + 4 > n) throw Odd("short"); size_t l = d[p] | d[p + 1] << 8; if ((l ^ 0xffff) != (size_t)(d[p + 2] | d[p + 3] << 8)) throw Odd("stored"); p += 4; if (p + l > n || o.size() + l > most) throw Odd("stored"); o.insert(o.end(), d + p, d + p + l); p += l; continue; }
        BYTE l[320] = {}; if (kind == 1) { for (int i = 0; i < 288; i++) l[i] = i < 144 ? 8 : i < 256 ? 9 : i < 280 ? 7 : 8; a.make(l, 288); std::fill(l, l + 30, (BYTE)5); b.make(l, 30); }
        else { int nl = bits(5) + 257, nd = bits(5) + 1, nc = bits(4) + 4; static const BYTE order[] = { 16,17,18,0,8,7,9,6,10,5,11,4,12,3,13,2,14,1,15 }; if (nl > 286 || nd > 30) throw Odd("table"); for (int i = 0; i < nc; i++) l[order[i]] = (BYTE)bits(3); Tree c; c.make(l, 19); std::fill(l, l + 320, (BYTE)0); for (int i = 0; i < nl + nd; ) { int s = next(c), r = 1; BYTE v = 0; if (s < 16) v = (BYTE)s; else if (s == 16) { if (!i) throw Odd("table"); v = l[i - 1]; r = 3 + bits(2); } else r = s == 17 ? 3 + bits(3) : 11 + bits(7); if (i + r > nl + nd) throw Odd("table"); while (r--) l[i++] = v; } a.make(l, nl); b.make(l + nl, nd); }
        for (;;) { int s = next(a); if (s < 256) { if (o.size() >= most) throw Odd("large"); o.push_back((BYTE)s); continue; } if (s == 256) break; if ((s -= 257) > 28) throw Odd("length"); int len = LB[s] + bits(LX[s]), q = next(b); if (q > 29) throw Odd("distance"); size_t back = DB[q] + bits(DX[q]); if (back > o.size() || o.size() + len > most) throw Odd("distance"); for (size_t f = o.size() - back; len--; f++) o.push_back(o[f]); } }
    return o;
}
static unsigned crc32(const BYTE *d, size_t n) { static unsigned t[256]; if (!t[1]) for (unsigned i = 0; i < 256; i++) { unsigned c = i; for (int k = 0; k < 8; k++) c = c & 1 ? 0xedb88320 ^ c >> 1 : c >> 1; t[i] = c; } unsigned c = ~0u; while (n--) c = t[(c ^ *d++) & 255] ^ c >> 8; return ~c; }

// ---- one picture
struct Limits { int wide; float quality; }; static Limits limitsOf(bool least) { return least ? Limits{ 860, .68f } : Limits{ 1280, .82f }; }
static void fit(int w, int h, const Limits &l, int &nw, int &nh) { int most = w > h * 5 / 4 ? l.wide * 7 / 5 : l.wide; nw = w; nh = h; if (w > most) { nw = most; nh = std::max(1, (int)lround((double)h * most / w)); } }      // a page over two sides may be wider
static int jpegColours(const Bytes &b, int &w, int &h) { size_t i = 2; if (b.size() < 4 || b[0] != 0xff || b[1] != 0xd8) return 0; while (i + 9 < b.size()) { if (b[i] != 0xff) return 0; int m = b[i + 1]; if (m == 0xff) { i++; continue; } if (m >= 0xc0 && m <= 0xcf && m != 0xc4 && m != 0xc8 && m != 0xcc) { h = b[i + 5] << 8 | b[i + 6]; w = b[i + 7] << 8 | b[i + 8]; return b[i + 9]; } i += 2 + (b[i + 2] << 8 | b[i + 3]); } return 0; }
static void noExif(Bytes &b) { for (size_t i = 2; i + 10 < b.size() && b[i] == 0xff && b[i + 1] >= 0xe0 && b[i + 1] <= 0xef; i += 2 + (b[i + 2] << 8 | b[i + 3])) if (b[i + 1] == 0xe1 && !memcmp(&b[i + 4], "Exif", 4)) b[i + 7] = 'x'; }      // a PDF does not turn its pictures

// ---- PDF
class Pdf {
public:
    struct Slot { int kind = 0; ull at = 0; int gen = 0; }; typedef vector<std::pair<string, string>> Dict;      // kind 1: at a place in the file, 2: inside object 'at', number 'gen'
    const Bytes b; std::map<int, Slot> x; Dict trail; bool streams = false;
    explicit Pdf(Bytes &&f) : b(std::move(f))
    {
        size_t tail = b.size() > 2048 ? b.size() - 2048 : 0, s = string::npos; for (size_t i = tail; i + 9 < b.size(); i++) if (!memcmp(&b[i], "startxref", 9)) s = i; if (s == string::npos) throw Odd("startxref"); ull at = number(s + 9); std::set<ull> seen; std::vector<ull> todo = { at };
        while (!todo.empty()) { at = todo.back(); todo.pop_back(); if (!seen.insert(at).second) continue; if (at >= b.size()) throw Odd("xref place"); Dict d = section((size_t)at); if (trail.empty()) trail = d; if (string v = get(d, "Prev"); !v.empty()) todo.push_back(std::stoull(v)); if (string v = get(d, "XRefStm"); !v.empty()) todo.push_back(std::stoull(v)); }      // the newest first; what it says stays
        std::erase_if(x, [](auto &q) { return !q.second.kind; }); if (get(trail, "Root").empty()) throw Odd("root");
    }
    static bool space(int c) { return c == ' ' || c == '\n' || c == '\r' || c == '\t' || c == '\f' || !c; } static bool sign(int c) { return c && strchr("()<>[]{}/%", c); }
    size_t skip(size_t p) const { while (p < b.size()) { if (space(b[p])) p++; else if (b[p] == '%') while (p < b.size() && b[p] != '\n' && b[p] != '\r') p++; else break; } return p; }
    bool word(size_t p, const char *w) const { size_t n = strlen(w); return p + n <= b.size() && !memcmp(&b[p], w, n); }
    ull number(size_t p) const { p = skip(p); if (p >= b.size() || !isdigit(b[p])) throw Odd("number"); ull v = 0; while (p < b.size() && isdigit(b[p])) v = v * 10 + b[p++] - '0'; return v; }
    size_t digits(size_t p) const { while (p < b.size() && isdigit(b[p])) p++; return p; }
    size_t value(size_t p, int deep = 0) const      // where the value that starts at p ends
    {
        if (p >= b.size() || deep > 60) throw Odd("value"); int c = b[p];
        if (c == '/') { for (p++; p < b.size() && !space(b[p]) && !sign(b[p]); p++) {} return p; }
        if (c == '(') { int d = 0; for (; p < b.size(); p++) { if (b[p] == '\\') p++; else if (b[p] == '(') d++; else if (b[p] == ')' && !--d) return p + 1; } throw Odd("string"); }
        if (c == '<' && word(p, "<<")) { for (p = skip(p + 2); !word(p, ">>"); p = skip(p)) p = value(p, deep + 1); return p + 2; }
        if (c == '<') { while (p < b.size() && b[p] != '>') p++; if (p >= b.size()) throw Odd("string"); return p + 1; }
        if (c == '[') { for (p = skip(p + 1); p < b.size() && b[p] != ']'; p = skip(p)) p = value(p, deep + 1); if (p >= b.size()) throw Odd("array"); return p + 1; }
        if (isdigit(c)) { size_t e = digits(p); if (e < b.size() && space(b[e])) { size_t g = skip(e), h = digits(g); if (h > g) { size_t r = skip(h); if (r > h && r < b.size() && b[r] == 'R' && (r + 1 >= b.size() || space(b[r + 1]) || sign(b[r + 1]))) return r + 1; } } }
        size_t s = p; while (p < b.size() && !space(b[p]) && !sign(b[p])) p++; if (p == s) throw Odd("mark"); return p;
    }
    string cut(size_t p, size_t e) const { return string((const char *)&b[p], e - p); }
    Dict dict(size_t p) const { if (!word(p, "<<")) throw Odd("dictionary"); Dict d; for (p = skip(p + 2); !word(p, ">>"); p = skip(p)) { if (b[p] != '/') throw Odd("key"); size_t e = value(p); string k = cut(p + 1, e); p = skip(e); e = value(p); d.push_back({ k, cut(p, e) }); p = e; } return d; }
    static string get(const Dict &d, const char *k) { for (auto &q : d) if (q.first == k) return q.second; return ""; }
    size_t head(int n, const Slot &s) const { size_t p = skip((size_t)s.at); if ((int)number(p) != n) throw Odd("object number"); p = skip(digits(p)); p = skip(digits(p)); if (!word(p, "obj")) throw Odd("object"); return skip(p + 3); }      // where its value starts
    static bool isRef(const string &r, int &n) { int g; char c = 0; return sscanf_s(r.c_str(), "%d %d %c", &n, &g, &c, 1) == 3 && c == 'R'; }
    string solve(string r)      // follows "12 0 R"
    {
        int n; for (int i = 0; i < 20 && isRef(r, n); i++) { auto s = x.find(n); if (s == x.end()) return "null"; if (s->second.kind == 1) { size_t p = head(n, s->second); r = cut(p, value(p)); } else r = packed((int)s->second.at, n); } return r;
    }
    static Dict dictOf(const string &r) { if (r.compare(0, 2, "<<")) return {}; Pdf t(r); return t.dict(0); }
    static vector<string> list(const string &r) { if (r.empty() || r == "null") return {}; if (r[0] != '[') return { r }; Pdf t(r); vector<string> v; for (size_t p = t.skip(1); p < t.b.size() && t.b[p] != ']'; p = t.skip(p)) { size_t e = t.value(p); v.push_back(t.cut(p, e)); p = e; } return v; }
    int whole(const Dict &d, const char *k, int none) { string s = solve(get(d, k)); return s.empty() || !(isdigit((BYTE)s[0]) || s[0] == '-') ? none : atoi(s.c_str()); }
    bool body(size_t p, const Dict &d, size_t &from, size_t &len)      // the data of a stream; p: the end of its dictionary
    {
        p = skip(p); if (!word(p, "stream")) return false; p += 6; if (word(p, "\r\n")) p += 2; else if (p < b.size() && (b[p] == '\n' || b[p] == '\r')) p++; else throw Odd("stream"); from = p; string l = busy ? get(d, "Length") : solve(get(d, "Length")); len = l.empty() ? 0 : (size_t)_strtoui64(l.c_str(), nullptr, 10);
        if (l.empty() || !isdigit((BYTE)l[0]) || from + len > b.size() || !word(skip(from + len), "endstream")) { static const char w[] = "endstream"; auto e = std::search(b.begin() + from, b.end(), w, w + 9); if (e == b.end()) throw Odd("endstream"); len = e - b.begin() - from; if (len && b[from + len - 1] == '\n') len--; if (len && b[from + len - 1] == '\r') len--; } return true;
    }
    Bytes unpacked(const Dict &d, const BYTE *p, size_t n, vector<string> &left)      // takes off the packing it knows; what is left over is named in left
    {
        vector<string> f = list(solve(get(d, "Filter"))), m = list(solve(get(d, "DecodeParms"))); for (auto &q : f) q = solve(q); Bytes o(p, p + n); size_t i = 0;
        for (; i < f.size() && f[i] == "/FlateDecode"; i++) { if (o.size() < 3) throw Odd("packing"); o = inflate(o.data() + 2, o.size() - 2, (size_t)900 << 20); Dict k = i < m.size() ? dictOf(solve(m[i])) : Dict(); int how = whole(k, "Predictor", 1); if (how > 1) o = predicted(o, how, whole(k, "Colors", 1), whole(k, "BitsPerComponent", 8), whole(k, "Columns", 1)); } left.assign(f.begin() + i, f.end()); return o;
    }
private:
    bool busy = true; std::map<int, std::map<int, string>> open;
    explicit Pdf(const string &s) : b(s.begin(), s.end()) {}
    static Bytes predicted(const Bytes &s, int how, int colours, int bits, int columns)
    {
        if (colours < 1 || colours > 8 || columns < 1 || columns > 100000 || (bits != 1 && bits != 2 && bits != 4 && bits != 8 && bits != 16)) throw Odd("predictor"); size_t one = std::max(1, colours * bits / 8), row = ((size_t)columns * colours * bits + 7) / 8; Bytes o;
        if (how == 2) { if (bits != 8) throw Odd("predictor"); o = s; for (size_t y = 0; y + row <= o.size(); y += row) for (size_t i = one; i < row; i++) o[y + i] += o[y + i - one]; return o; }
        size_t rows = (s.size() + row) / (row + 1); o.resize(rows * row); for (size_t y = 0; y < rows; y++) { const BYTE *q = &s[y * (row + 1)]; size_t have = std::min(row, s.size() - y * (row + 1) - 1); BYTE *t = &o[y * row]; const BYTE *u = y ? t - row : nullptr; for (size_t i = 0; i < have; i++) { int a = i >= one ? t[i - one] : 0, up = u ? u[i] : 0, c = u && i >= one ? u[i - one] : 0, v = 0; switch (*q) { case 0: break; case 1: v = a; break; case 2: v = up; break; case 3: v = (a + up) / 2; break; case 4: { int e = a + up - c, x1 = abs(e - a), x2 = abs(e - up), x3 = abs(e - c); v = x1 <= x2 && x1 <= x3 ? a : x2 <= x3 ? up : c; } break; default: throw Odd("predictor"); } t[i] = (BYTE)(q[1 + i] + v); } } return o;
    }
    Dict section(size_t p)
    {
        p = skip(p); if (word(p, "xref")) {
            for (p = skip(p + 4); p < b.size() && isdigit(b[p]); p = skip(p)) { int first = (int)number(p); p = skip(digits(p)); int count = (int)number(p); p = digits(p); for (int i = 0; i < count; i++) { p = skip(p); ull at = number(p); p = skip(digits(p)); int gen = (int)number(p); p = skip(digits(p)); if (p >= b.size() || (b[p] != 'n' && b[p] != 'f')) throw Odd("xref"); x.emplace(first + i, Slot{ b[p] == 'n' && at ? 1 : 0, at, gen }); p++; } }
            if (!word(p, "trailer")) throw Odd("trailer"); return dict(skip(p + 7)); }
        streams = true; size_t q = skip(digits(p)); q = skip(digits(q)); if (!word(q, "obj")) throw Odd("xref"); q = skip(q + 3); Dict d = dict(q); if (get(d, "Type") != "/XRef") throw Odd("xref"); size_t from, len; busy = true; if (!body(value(q), d, from, len)) throw Odd("xref"); vector<string> left; Bytes t = unpacked(d, &b[from], len, left); if (!left.empty()) throw Odd("xref");
        vector<int> w; for (auto &s : list(get(d, "W"))) w.push_back(atoi(s.c_str())); if (w.size() != 3 || w[0] < 0 || w[1] < 0 || w[2] < 0 || w[0] > 8 || w[1] > 8 || w[2] > 8) throw Odd("xref"); vector<string> in = list(get(d, "Index")); if (in.empty()) in = { "0", get(d, "Size") }; size_t at = 0, row = w[0] + w[1] + w[2];
        for (size_t k = 0; k + 1 < in.size(); k += 2) for (int i = 0, first = atoi(in[k].c_str()), n = atoi(in[k + 1].c_str()); i < n; i++, at += row) { if (at + row > t.size()) throw Odd("xref"); ull v[3] = { w[0] ? 0ull : 1ull, 0, 0 }; size_t o = at; for (int j = 0; j < 3; j++) for (int c = 0; c < w[j]; c++) v[j] = v[j] << 8 | t[o++]; x.emplace(first + i, Slot{ v[0] == 1 || v[0] == 2 ? (int)v[0] : 0, v[1], (int)v[2] }); } return d;
    }
    string packed(int stm, int n)
    {
        auto o = open.find(stm); if (o == open.end()) { auto s = x.find(stm); if (s == x.end() || s->second.kind != 1) throw Odd("object stream"); size_t p = head(stm, s->second), from, len; Dict d = dict(p); if (!body(value(p), d, from, len)) throw Odd("object stream"); vector<string> left; Bytes t = unpacked(d, &b[from], len, left); if (!left.empty()) throw Odd("object stream"); int count = whole(d, "N", 0), first = whole(d, "First", 0); std::map<int, string> m; Pdf q(string(t.begin(), t.end())); size_t h = 0; for (int i = 0; i < count; i++) { h = q.skip(h); int k = (int)q.number(h); h = q.skip(q.digits(h)); size_t at = q.skip((size_t)q.number(h) + first); h = q.digits(h); m[k] = q.cut(at, q.value(at)); } o = open.emplace(stm, std::move(m)).first; } auto v = o->second.find(n); return v == o->second.end() ? "null" : v->second;
    }
    friend wstring shrinkPdf(const wstring &, const wstring &, bool, const Part &);
public:
    void ready() { busy = false; }
};
static wstring shrinkPdf(const wstring &from, const wstring &to, bool least, const Part &part)
{
    Bytes file = readAll(from); if (file.size() < 100) return L"it could not be read"; ull was = file.size(); Pdf p(std::move(file)); p.ready(); if (!p.get(p.trail, "Encrypt").empty()) return L"it is locked"; Limits lim = limitsOf(least); std::ofstream o(fs::path(to), std::ios::binary); std::map<int, ull> at; ull pos = 0; int changed = 0; size_t seen = 0; std::set<int> masks;
    auto out = [&](const void *d, size_t n) { o.write((const char *)d, n); pos += n; }; auto say = [&](const string &s) { out(s.data(), s.size()); }; say("%PDF-1.7\n%\xe2\xe3\xcf\xd3\n");
    for (auto &[n, s] : p.x) if (s.kind == 1) { size_t h = p.head(n, s); if (p.word(h, "<<")) { int m; if (Pdf::isRef(p.get(p.dict(h), "SMask"), m)) masks.insert(m); } }
    auto colours = [&](const string &raw, Bytes &palette) { string c = p.solve(raw); if (c == "/DeviceRGB") return 3; if (c == "/DeviceGray") return 1; vector<string> v = Pdf::list(c); if (v.size() < 2 || c[0] != '[') return 0; auto plain = [&](const string &q) { string k = p.solve(q); if (k == "/DeviceRGB") return 3; if (k == "/DeviceGray") return 1; vector<string> w = Pdf::list(k); if (w.size() < 2) return 0; if (w[0] == "/CalRGB") return 3; if (w[0] == "/CalGray") return 1; return w[0] == "/ICCBased" ? p.whole(Pdf::dictOf(p.solve(w[1])), "N", 0) : 0; };
        if (v[0] != "/Indexed") return plain(c); if (v.size() < 4 || p.solve(v[1]) != "/DeviceRGB") return 0; string t = p.solve(v[3]); int m; if (t.size() > 2 && t[0] == '<' && t[1] != '<') { int hi = -1; for (char q : t) { int k = q >= '0' && q <= '9' ? q - '0' : (q | 32) >= 'a' && (q | 32) <= 'f' ? (q | 32) - 'a' + 10 : -1; if (k < 0) continue; if (hi < 0) hi = k; else palette.push_back((BYTE)(hi << 4 | k)), hi = -1; } } else if (Pdf::isRef(v[3], m) && t.compare(0, 2, "<<") == 0) { size_t h = p.head(m, p.x[m]), f, l; auto d = p.dict(h); vector<string> left; if (p.body(p.value(h), d, f, l)) palette = p.unpacked(d, &p.b[f], l, left); if (!left.empty()) palette.clear(); } return palette.size() >= 3 ? 1 : 0; };
    auto picture = [&](int n, const Pdf::Dict &d, size_t f, size_t l) -> bool {      // a smaller one in its place?
        if (l < 12000 || p.solve(p.get(d, "Subtype")) != "/Image" || masks.count(n) || p.solve(p.get(d, "ImageMask")) == "true" || !p.get(d, "Matte").empty() || p.solve(p.get(d, "Mask")).substr(0, 1) == "[") return false; vector<string> names = Pdf::list(p.solve(p.get(d, "Filter"))); if (names.empty() || names.size() > 2) return false; for (auto &q : names) if ((q = p.solve(q)) != "/FlateDecode" && q != "/DCTDecode") return false; if (p.solve(p.get(d, "DecodeParms")).find("ColorTransform") != string::npos) return false;
        if (int m; Pdf::isRef(p.get(d, "SMask"), m)) if (p.solve(p.get(d, "SMask")).find("/Matte") != string::npos) return false; int w = p.whole(d, "Width", 0), h = p.whole(d, "Height", 0); if (w < 8 || h < 8 || (double)w * h > 2.5e8) return false; Bytes pal; int c = colours(p.get(d, "ColorSpace"), pal); if (c != 1 && c != 3) return false; if (!pal.empty() && !p.get(d, "Decode").empty()) return false;
        int nw, nh; fit(w, h, lim, nw, nh); bool jpeg = names.back() == "/DCTDecode"; if (jpeg && nw == w && l * 8. / w / h < (least ? .9 : 1.6)) return false;      // small and packed well already
        vector<string> left; Bytes raw; Raster r; if (!(jpeg && names.size() == 1)) raw = p.unpacked(d, &p.b[f], l, left); else raw.assign(&p.b[f], &p.b[f] + l);
        if (jpeg) { int jw = 0, jh = 0; if (!pal.empty() || jpegColours(raw, jw, jh) != c || jw != w || jh != h) return false; noExif(raw); if (!decodePicture(raw, r, 0, 0) || r.w != w || r.h != h) return false; }
        else { if (p.whole(d, "BitsPerComponent", 0) != 8 || raw.size() < (size_t)w * h * c) return false; r.w = w; r.h = h; r.bgr.resize((size_t)w * h * 3); for (size_t i = 0, m = (size_t)w * h; i < m; i++) { const BYTE *q; BYTE g[3]; if (!pal.empty()) { size_t k = std::min((size_t)raw[i], pal.size() / 3 - 1) * 3; q = &pal[k]; } else if (c == 1) { g[0] = g[1] = g[2] = raw[i]; q = g; } else q = &raw[i * 3]; r.bgr[i * 3] = q[2]; r.bgr[i * 3 + 1] = q[1]; r.bgr[i * 3 + 2] = q[0]; } }
        raw = Bytes(); if (nw != w && !scaleRaster(r, nw, nh)) return false; bool grey = c == 1 && pal.empty(); Bytes j = encodeJpeg(r, lim.quality, false, grey); if (j.empty() || j.size() > l * .85) return false;
        string t = std::to_string(n) + " " + std::to_string(p.x[n].gen) + " obj\n<<"; for (auto &[k, v] : d) if (k != "Width" && k != "Height" && k != "Filter" && k != "DecodeParms" && k != "Length" && k != "BitsPerComponent" && !(k == "ColorSpace" && !pal.empty())) t += " /" + k + " " + v; if (!pal.empty()) t += " /ColorSpace /DeviceRGB"; t += " /Width " + std::to_string(nw) + " /Height " + std::to_string(nh) + " /BitsPerComponent 8 /Filter /DCTDecode /Length " + std::to_string(j.size()) + " >>\nstream\n"; at[n] = pos; say(t); out(j.data(), j.size()); say("\nendstream\nendobj\n"); changed++; return true; };
    vector<std::pair<ull, int>> order; for (auto &[n, s] : p.x) if (s.kind == 1) order.push_back({ s.at, n }); std::sort(order.begin(), order.end());
    for (auto &[place, n] : order) {
        if (progress.cancel) return L"stopped"; part(.94 * seen++ / order.size()); size_t h = p.head(n, p.x[n]), e = p.value(h), f, l; string start = std::to_string(n) + " " + std::to_string(p.x[n].gen) + " obj\n";
        if (!p.word(h, "<<")) { at[n] = pos; say(start); out(&p.b[h], e - h); say("\nendobj\n"); continue; } auto d = p.dict(h); if (p.get(d, "Type") == "/XRef" || !p.get(d, "Linearized").empty()) continue;
        if (!p.body(e, d, f, l)) { at[n] = pos; say(start); out(&p.b[h], e - h); say("\nendobj\n"); continue; } if (picture(n, d, f, l)) continue;
        at[n] = pos; string t = start + "<<"; for (auto &[k, v] : d) if (k != "Length") t += " /" + k + " " + v; say(t + " /Length " + std::to_string(l) + " >>\nstream\n"); if (l) out(&p.b[f], l); say("\nendstream\nendobj\n"); }
    if (!changed) { o.close(); DeleteFileW(to.c_str()); return L""; }
    int top = 0; bool packed = false; for (auto &[n, s] : p.x) { top = std::max(top, n); packed |= s.kind == 2; } string keep; for (auto k : { "Root", "Info", "ID" }) if (string v = p.get(p.trail, k); !v.empty()) keep += string(" /") + k + " " + v; ull start = pos;
    if (!packed) { string t = "xref\n0 " + std::to_string(top + 1) + "\n0000000000 65535 f \n"; for (int n = 1; n <= top; n++) { char q[24]; auto a = at.find(n); if (a == at.end()) memcpy(q, "0000000000 65535 f \n", 21); else snprintf(q, 24, "%010llu %05d n \n", a->second, p.x[n].gen); t += q; } say(t + "trailer\n<< /Size " + std::to_string(top + 1) + keep + " >>\n"); }
    else { string t; int me = ++top; at[me] = pos; for (int n = 0; n <= top; n++) { int k = 0, g = n ? 0 : 65535; ull a = 0; if (auto q = at.find(n); q != at.end()) { k = 1; a = q->second; g = n == me ? 0 : p.x[n].gen; } else if (auto s = p.x.find(n); s != p.x.end() && s->second.kind == 2) { k = 2; a = s->second.at; g = s->second.gen; if (g > 65535) throw Odd("index"); } t += (char)k; for (int i = 4; i >= 0; i--) t += (char)(a >> i * 8); t += (char)(g >> 8); t += (char)g; } say(std::to_string(me) + " 0 obj\n<< /Type /XRef /W [1 5 2] /Size " + std::to_string(top + 1) + keep + " /Length " + std::to_string(t.size()) + " >>\nstream\n" + t + "\nendstream\nendobj\n"); }
    say("startxref\n" + std::to_string(start) + "\n%%EOF\n"); o.close(); return o.fail() ? L"this PC's disk is full" : L"";
}
static wstring samePdf(const wstring &a, const wstring &b)      // drawn by Windows: as many pages, and they look the same
{
    using namespace winrt::Windows; try {
        Data::Pdf::PdfDocument d[2] = { nullptr, nullptr }; int k = 0; for (auto &f : { a, b }) d[k++] = Data::Pdf::PdfDocument::LoadFromFileAsync(Storage::StorageFile::GetFileFromPathAsync(f).get()).get(); unsigned n = d[0].PageCount(); if (!n || d[1].PageCount() != n) return L"the smaller one was not right"; std::set<unsigned> look = { 0u, n / 4, n / 2, n * 3 / 4, n - 1 };
        for (unsigned i : look) { Raster r[2]; for (k = 0; k < 2; k++) { Storage::Streams::InMemoryRandomAccessStream m; Data::Pdf::PdfPageRenderOptions o; o.DestinationWidth(200); auto pg = d[k].GetPage(i); pg.RenderToStreamAsync(m, o).get(); Storage::Streams::DataReader rd(m.GetInputStreamAt(0)); rd.LoadAsync((uint32_t)m.Size()).get(); Bytes q((size_t)m.Size()); rd.ReadBytes(q); if (!decodePicture(q, r[k], 0, 0)) return L"it could not be checked"; } if (r[0].w != r[1].w || r[0].h != r[1].h) return L"the smaller one was not right"; double off = 0; for (size_t j = 0; j < r[0].bgr.size(); j++) off += abs(r[0].bgr[j] - r[1].bgr[j]); if (off / r[0].bgr.size() > 9) return L"the smaller one did not look the same"; } return L"";
    } catch (...) { return L"it could not be checked"; }
}

// ---- EPUB: a zip file
static unsigned u16(const Bytes &b, size_t p) { if (p + 2 > b.size()) throw Odd("zip"); return b[p] | b[p + 1] << 8; } static unsigned u32(const Bytes &b, size_t p) { return u16(b, p) | (unsigned)u16(b, p + 2) << 16; }
struct Packed { string name; unsigned how, sum, size, full; size_t at; Bytes central; };
static vector<Packed> zipParts(const Bytes &b)
{
    size_t e = string::npos; for (size_t i = b.size() < 22 ? 0 : b.size() - 21; i-- > 0 && b.size() - i < 70000; ) if (!memcmp(&b[i], "PK\5\6", 4)) { e = i; break; } if (e == string::npos) throw Odd("zip"); unsigned n = u16(b, e + 10); size_t p = u32(b, e + 16); if (n == 0xffff || p == 0xffffffff) throw Odd("zip64"); vector<Packed> v;
    for (unsigned i = 0; i < n; i++) { if (p + 46 > b.size() || memcmp(&b[p], "PK\1\2", 4)) throw Odd("zip"); Packed q; if (u16(b, p + 8) & 1) throw Odd("locked"); q.how = u16(b, p + 10); q.sum = u32(b, p + 16); q.size = u32(b, p + 20); q.full = u32(b, p + 24); size_t nl = u16(b, p + 28), all = 46 + nl + u16(b, p + 30) + u16(b, p + 32), h = u32(b, p + 42); if (p + all > b.size() || h + 30 > b.size() || memcmp(&b[h], "PK\3\4", 4)) throw Odd("zip"); q.name.assign((const char *)&b[p + 46], nl); q.at = h + 30 + u16(b, h + 26) + u16(b, h + 28); if (q.at + q.size > b.size()) throw Odd("zip"); q.central.assign(b.begin() + p, b.begin() + p + 46 + nl); v.push_back(std::move(q)); p += all; } return v;
}
static Bytes zipData(const Bytes &b, const Packed &q) { if (q.how == 0) return Bytes(b.begin() + q.at, b.begin() + q.at + q.size); if (q.how != 8) throw Odd("packing"); Bytes d = inflate(&b[q.at], q.size, (size_t)400 << 20); if (d.size() != q.full || crc32(d.data(), d.size()) != q.sum) throw Odd("sum"); return d; }
static wstring shrinkEpub(const wstring &from, const wstring &to, bool least, const Part &part)
{
    Bytes b = readAll(from); if (b.empty()) return L"it could not be read"; auto v = zipParts(b); Limits lim = limitsOf(least); std::ofstream o(fs::path(to), std::ios::binary); ull pos = 0; int changed = 0; size_t seen = 0; string dir; auto put16 = [](Bytes &t, size_t at, unsigned x) { t[at] = (BYTE)x; t[at + 1] = (BYTE)(x >> 8); }; auto put32 = [&](Bytes &t, size_t at, unsigned x) { put16(t, at, x & 0xffff); put16(t, at + 2, x >> 16); };
    for (auto &q : v) {
        if (progress.cancel) return L"stopped"; part(.94 * seen++ / v.size()); string e = q.name.size() > 5 ? q.name.substr(q.name.rfind('.') == string::npos ? q.name.size() : q.name.rfind('.')) : ""; for (char &c : e) c = (char)tolower(c); Bytes made; bool png = e == ".png";
        if (q.size > 12000 && (png || e == ".jpg" || e == ".jpeg")) try { Bytes d = zipData(b, q); int w = 0, h = 0, nw, nh; if (png) { if (d.size() > 33 && !memcmp(&d[1], "PNG", 3)) { w = d[18] << 8 | d[19]; h = d[22] << 8 | d[23]; } } else if (jpegColours(d, w, h) == 4) w = 0; if (w > 7 && h > 7) { fit(w, h, lim, nw, nh); Raster r; bool alpha = png && (d[25] & 4 || std::search(d.begin(), d.begin() + std::min<size_t>(d.size(), 4000), (const BYTE *)"tRNS", (const BYTE *)"tRNS" + 4) != d.begin() + std::min<size_t>(d.size(), 4000)); if (png ? nw != w && !alpha : nw != w || d.size() * 8. / w / h >= (least ? .9 : 1.6)) if (decodePicture(d, r, 0, 0)) { fit(r.w, r.h, lim, nw, nh); if (nw == r.w || scaleRaster(r, nw, nh)) made = png ? encodePng(r) : encodeJpeg(r, lim.quality, false); } if (made.size() > q.size * .85) made.clear(); } } catch (const Odd &) { made.clear(); }      // left as it is
        const BYTE *d = made.empty() ? b.data() + q.at : made.data(); unsigned n = made.empty() ? q.size : (unsigned)made.size(); Bytes c = q.central; if (!made.empty()) { changed++; q.how = 0; q.full = n; q.sum = crc32(d, n); }
        put16(c, 8, u16(c, 8) & ~8u); put16(c, 10, q.how); put32(c, 16, q.sum); put32(c, 20, n); put32(c, 24, q.full); put16(c, 30, 0); put16(c, 32, 0); put32(c, 42, (unsigned)pos); Bytes l(30); memcpy(l.data(), "PK\3\4", 4); memcpy(&l[4], &c[6], 24); put16(l, 28, 0); o.write((char *)l.data(), 30); o.write(q.name.data(), q.name.size()); o.write((const char *)d, n); pos += 30 + q.name.size() + n; if (pos > 0xf0000000) throw Odd("large"); dir.append((char *)c.data(), c.size()); }
    if (!changed) { o.close(); DeleteFileW(to.c_str()); return L""; } Bytes e(22); memcpy(e.data(), "PK\5\6", 4); put16(e, 8, (unsigned)v.size()); put16(e, 10, (unsigned)v.size()); put32(e, 12, (unsigned)dir.size()); put32(e, 16, (unsigned)pos); o.write(dir.data(), dir.size()); o.write((char *)e.data(), 22); o.close(); if (o.fail()) return L"this PC's disk is full";
    Bytes f = readAll(to); auto w = zipParts(f); if (w.size() != v.size()) return L"the smaller one was not right"; for (size_t i = 0; i < w.size(); i++) if (w[i].name != v[i].name || (w[i].size && w[i].how != 99 && crc32(zipData(f, w[i]).data(), w[i].full) != w[i].sum)) return L"the smaller one was not right"; return L"";
}
wstring shrinkBook(const wstring &from, const wstring &to, bool least, const Part &part)
{
    wstring e = fs::path(from).extension().wstring(); try { std::error_code q; if (!_wcsicmp(e.c_str(), L".pdf")) { wstring why = shrinkPdf(from, to, least, part); return !why.empty() || !fs::exists(to, q) ? why : samePdf(from, to); } if (!_wcsicmp(e.c_str(), L".epub")) return shrinkEpub(from, to, least, part); return L"only PDF and EPUB books can be made smaller"; }
    catch (const Odd &o) { return !strcmp(o.what(), "locked") ? L"it is locked" : L"it is built in an unusual way"; } catch (const std::bad_alloc &) { return L"it is too large for this PC's memory"; } catch (const std::exception &) { return L"it is built in an unusual way"; }
}
