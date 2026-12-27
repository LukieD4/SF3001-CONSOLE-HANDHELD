// Comics as PDF: page by page straight to disk, with the words found by Windows' own text recognition.
#include "app.h"
#include <winrt/Windows.Foundation.h>
#include <winrt/Windows.Foundation.Collections.h>
#include <winrt/Windows.Globalization.h>
#include <winrt/Windows.Graphics.Imaging.h>
#include <winrt/Windows.Media.Ocr.h>
#include <winrt/Windows.Security.Cryptography.h>
#include <winrt/Windows.Storage.Streams.h>
#include <bcrypt.h>
#include <wincodec.h>
#include <algorithm>
#include <filesystem>
#include <fstream>
using std::string; using namespace winrt::Windows; using winrt::com_ptr; using winrt::check_hresult;

static string num(double v) { char b[40]; snprintf(b, 40, "%.3f", v); string s = b; while (s.back() == '0') s.pop_back(); if (s.back() == '.') s.pop_back(); return s.empty() || s == "-0" ? "0" : s; }
static string hexa(const BYTE *p, size_t n) { static const char *h = "0123456789abcdef"; string s; s.reserve(n * 2); for (size_t i = 0; i < n; i++) { s += h[p[i] >> 4]; s += h[p[i] & 15]; } return s; }
static string quoted(const string &b) { string s = "("; for (char c : b) { if (c == '(' || c == ')' || c == '\\') { s += '\\'; s += c; } else if (c == '\r') s += "\\r"; else if (c == '\n') s += "\\n"; else s += c; } return s + ")"; }
static string utf8(const wstring &w) { return winrt::to_string(w); }
static string words(const wstring &w) { if (std::all_of(w.begin(), w.end(), [](wchar_t c) { return c < 128; })) return quoted(utf8(w)); string s = "<feff"; for (wchar_t c : w) { BYTE b[2] = { (BYTE)(c >> 8), (BYTE)c }; s += hexa(b, 2); } return s + ">"; }
static string xml(const wstring &w) { string s; for (char c : utf8(w)) { if (c == '&') s += "&amp;"; else if (c == '<') s += "&lt;"; else if (c == '>') s += "&gt;"; else if ((BYTE)c >= 32 || c == '\n' || c == '\t') s += c; } return s; }
static string cp1252(const wstring &w) { int n = WideCharToMultiByte(1252, 0, w.c_str(), (int)w.size(), nullptr, 0, "?", nullptr); string s(n, 0); WideCharToMultiByte(1252, 0, w.c_str(), (int)w.size(), s.data(), n, "?", nullptr); return s; }
static const short HELV[95] = { 278,278,355,556,556,889,667,191,333,333,389,584,278,333,278,278,556,556,556,556,556,556,556,556,556,556,278,278,584,584,584,556,1015,667,667,722,722,667,611,778,722,278,500,667,556,833,722,778,667,778,722,667,611,722,667,944,667,667,611,278,278,278,469,556,333,556,556,500,556,556,278,556,556,222,222,500,222,833,556,556,556,556,333,500,278,556,500,722,500,500,500,334,260,334,584 };

struct JpegFacts { int w = 0, h = 0, colours = 0, turn = 1; };
static JpegFacts jpegFacts(const vector<BYTE> &b)
{
    JpegFacts j; if (b.size() < 4 || b[0] != 0xff || b[1] != 0xd8) return j; size_t i = 2;
    while (i + 9 < b.size()) {
        if (b[i] != 0xff) return {}; int m = b[i + 1]; if (m == 0xff) { i++; continue; } size_t n = b[i + 2] << 8 | b[i + 3];
        if (m == 0xe1 && n > 16 && i + 2 + n <= b.size() && !memcmp(&b[i + 4], "Exif", 4)) { const BYTE *t = &b[i + 10]; size_t len = n - 8; bool le = t[0] == 'I'; auto u16 = [&](size_t o) { return o + 2 > len ? 0 : le ? t[o] | t[o + 1] << 8 : t[o] << 8 | t[o + 1]; }; auto u32 = [&](size_t o) -> size_t { return le ? u16(o) | (size_t)u16(o + 2) << 16 : (size_t)u16(o) << 16 | u16(o + 2); }; size_t o = u32(4); int c = u16(o); for (int k = 0; k < c && o + 14 + k * 12 <= len; k++) if (u16(o + 2 + k * 12) == 274) j.turn = u16(o + 10 + k * 12); }
        if (m >= 0xc0 && m <= 0xcf && m != 0xc4 && m != 0xc8 && m != 0xcc) { j.h = b[i + 5] << 8 | b[i + 6]; j.w = b[i + 7] << 8 | b[i + 8]; j.colours = b[i + 9]; return j; } i += 2 + n; }
    return {};
}
struct PngParts { bool ok = false; unsigned w = 0, h = 0; int bits = 0, kind = 0; vector<BYTE> plte, data; };
static PngParts pngParts(const vector<BYTE> &b)      // a PNG's own packed picture fits into a PDF as it is, unless it is see-through or interlaced
{
    PngParts p; static const BYTE sig[8] = { 0x89, 'P', 'N', 'G', 13, 10, 26, 10 }; if (b.size() < 33 || memcmp(b.data(), sig, 8)) return p; int lace = 0; size_t i = 8;
    while (i + 8 <= b.size()) { size_t n = (size_t)b[i] << 24 | b[i + 1] << 16 | b[i + 2] << 8 | b[i + 3]; const char *t = (const char *)&b[i + 4]; if (i + 12 + n > b.size()) return p; const BYTE *d = b.data() + i + 8; if (!memcmp(t, "IHDR", 4) && n >= 13) { p.w = d[0] << 24 | d[1] << 16 | d[2] << 8 | d[3]; p.h = d[4] << 24 | d[5] << 16 | d[6] << 8 | d[7]; p.bits = d[8]; p.kind = d[9]; lace = d[12]; } else if (!memcmp(t, "PLTE", 4)) p.plte.assign(d, d + n); else if (!memcmp(t, "IDAT", 4)) p.data.insert(p.data.end(), d, d + n); else if (!memcmp(t, "tRNS", 4)) return p; i += 12 + n; }
    p.ok = !lace && p.bits <= 8 && (p.kind == 0 || p.kind == 2 || (p.kind == 3 && p.plte.size() >= 3)) && !p.data.empty(); return p;
}
static vector<vector<Word>> recognise(const Raster &r)      // small lettering reads better enlarged
{
    vector<vector<Word>> out; try {
        static thread_local Media::Ocr::OcrEngine engine = Media::Ocr::OcrEngine::TryCreateFromUserProfileLanguages(); if (!engine) return out; double big = std::max(r.w, r.h), k = std::min({ 3.0, std::max(1.0, 2600 / big), 9000 / big }); UINT w = std::max(40, (int)lround(r.w * k)), h = std::max(40, (int)lround(r.h * k));
        com_ptr<IWICImagingFactory> f; check_hresult(CoCreateInstance(CLSID_WICImagingFactory, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(f.put()))); com_ptr<IWICBitmap> b; check_hresult(f->CreateBitmapFromMemory(r.w, r.h, GUID_WICPixelFormat24bppBGR, r.w * 3, (UINT)r.bgr.size(), (BYTE *)r.bgr.data(), b.put()));
        com_ptr<IWICFormatConverter> c; check_hresult(f->CreateFormatConverter(c.put())); check_hresult(c->Initialize(b.get(), GUID_WICPixelFormat8bppGray, WICBitmapDitherTypeNone, nullptr, 0, WICBitmapPaletteTypeCustom)); com_ptr<IWICBitmapScaler> z; check_hresult(f->CreateBitmapScaler(z.put())); check_hresult(z->Initialize(c.get(), w, h, WICBitmapInterpolationModeHighQualityCubic)); vector<BYTE> px((size_t)w * h); check_hresult(z->CopyPixels(nullptr, w, (UINT)px.size(), px.data()));
        auto s = Graphics::Imaging::SoftwareBitmap::CreateCopyFromBuffer(Security::Cryptography::CryptographicBuffer::CreateFromByteArray(px), Graphics::Imaging::BitmapPixelFormat::Gray8, w, h);
        for (auto &&l : engine.RecognizeAsync(s).get().Lines()) { vector<Word> v; for (auto &&o : l.Words()) { auto q = o.BoundingRect(); v.push_back({ wstring(o.Text()), q.X / w, q.Y / h, q.Width / w, q.Height / h }); } out.push_back(v); }
    } catch (...) {} return out;
}

struct ComicFile::Inside {
    std::ofstream f; vector<unsigned long long> at; int widest = 0; struct Page { int obj; wstring mark; }; vector<Page> pages; int root, tree, info, font;
    int next() { at.push_back(0); return (int)at.size(); }
    int put(const string &body, int n = 0) { if (!n) n = next(); at[n - 1] = f.tellp(); f << n << " 0 obj\n" << body << "\nendobj\n"; return n; }
    int stream(const string &head, const void *d, size_t len) { int n = next(); at[n - 1] = f.tellp(); f << n << " 0 obj\n<< " << head << " /Length " << len << " >>\nstream\n"; f.write((const char *)d, len); f << "\nendstream\nendobj\n"; return n; }
};
ComicFile::ComicFile() = default; ComicFile::~ComicFile() = default; int ComicFile::pages() const { return in ? (int)in->pages.size() : 0; }
bool ComicFile::open(const wstring &path, int widest)
{
    in = std::make_unique<Inside>(); in->f.open(std::filesystem::path(path), std::ios::binary); in->widest = widest; in->f << "%PDF-1.7\n%\xe2\xe3\xcf\xd3\n"; in->root = in->next(); in->tree = in->next(); in->info = in->next(); in->font = in->next(); in->put("<< /Type /Font /Subtype /Type1 /BaseFont /Helvetica /Encoding /WinAnsiEncoding >>", in->font); return (bool)in->f;
}
wstring ComicFile::add(const vector<BYTE> &b, const wstring &mark, wstring *said)
{
    Raster r; if (!decodePicture(b, r, in->widest, 0)) return L"a page cannot be opened as a picture"; int im; double pw = r.w, ph = r.h;
    auto head = [](unsigned w, unsigned h, int bits, const string &space) { return "/Type /XObject /Subtype /Image /Width " + std::to_string(w) + " /Height " + std::to_string(h) + " /BitsPerComponent " + std::to_string(bits) + " /ColorSpace " + space + " /Filter "; };
    JpegFacts j = jpegFacts(b); PngParts p; bool plain = j.w && j.turn == 1 && (j.colours == 1 || j.colours == 3); auto keep = [&] { return in->stream(head(j.w, j.h, 8, j.colours == 1 ? "/DeviceGray" : "/DeviceRGB") + "/DCTDecode", b.data(), b.size()); };
    if (!in->widest && plain) im = keep(); else if (!in->widest && (p = pngParts(b)).ok) im = in->stream(head(p.w, p.h, p.bits, p.kind == 0 ? "/DeviceGray" : p.kind == 2 ? "/DeviceRGB" : "[/Indexed /DeviceRGB " + std::to_string(p.plte.size() / 3 - 1) + " <" + hexa(p.plte.data(), p.plte.size()) + ">]") + "/FlateDecode /DecodeParms << /Predictor 15 /Colors " + (p.kind == 2 ? "3" : "1") + " /BitsPerComponent " + std::to_string(p.bits) + " /Columns " + std::to_string(p.w) + " >>", p.data.data(), p.data.size());
    else { auto q = encodeJpeg(r, in->widest ? .86f : .95f, !in->widest); if (q.empty()) return L"a page could not be converted"; if (in->widest && plain && j.w <= in->widest && b.size() <= q.size()) im = keep(); else im = in->stream(head(r.w, r.h, 8, "/DeviceRGB") + "/DCTDecode", q.data(), q.size()); }      // small enough already: not a second loss
    auto lines = recognise(r); double w = 612, h = w * ph / pw; if (h > 14400) { w *= 14400 / h; h = 14400; }      // 14400: the tallest page the format allows
    string c = "q " + num(w) + " 0 0 " + num(h) + " 0 0 cm /Im Do Q\n"; if (!lines.empty()) { c += "BT 3 Tr"; for (auto &l : lines) { if (said && !said->empty()) *said += L"\n"; bool first = true; for (auto &o : l) { if (said) { if (!first) *said += L" "; *said += o.t; } first = false; string t = cp1252(o.t); double size = std::max(1.0, o.h * h), wide = 0; for (BYTE x : t) wide += x >= 32 && x < 127 ? HELV[x - 32] : 556; wide *= size / 1000; if (wide > 0) c += "\n/F1 " + num(size) + " Tf " + num(std::min(1000.0, o.w * w / wide * 100)) + " Tz 1 0 0 1 " + num(o.x * w) + " " + num(h - (o.y + o.h * .85) * h) + " Tm " + quoted(t + " ") + " Tj"; } } c += "\nET"; }
    int text = in->stream("", c.data(), c.size()); in->pages.push_back({ in->put("<< /Type /Page /Parent " + std::to_string(in->tree) + " 0 R /MediaBox [0 0 " + num(w) + " " + num(h) + "] /Resources << /XObject << /Im " + std::to_string(im) + " 0 R >> /Font << /F1 " + std::to_string(in->font) + " 0 R >> >> /Contents " + std::to_string(text) + " 0 R >>"), mark }); return in->f ? L"" : L"this PC's disk is full";
}
bool ComicFile::finish(const ComicInfo &i)
{
    auto R = [](int n) { return std::to_string(n) + " 0 R"; }; auto &pg = in->pages; string kids; for (auto &p : pg) kids += R(p.obj) + " "; in->put("<< /Type /Pages /Count " + std::to_string(pg.size()) + " /Kids [" + kids + "] >>", in->tree); int outline = in->next(); vector<int> m; for (size_t k = 0; k < pg.size(); k++) m.push_back(in->next());
    for (size_t k = 0; k < pg.size(); k++) in->put("<< /Title " + words(L"Page " + std::to_wstring(k + 1) + (pg[k].mark.empty() ? L"" : L"  (" + pg[k].mark + L")")) + " /Parent " + R(outline) + " /Dest [" + R(pg[k].obj) + " /Fit]" + (k ? " /Prev " + R(m[k - 1]) : "") + (k + 1 < m.size() ? " /Next " + R(m[k + 1]) : "") + " >>", m[k]);
    in->put("<< /Type /Outlines /Count " + std::to_string(m.size()) + " /First " + R(m[0]) + " /Last " + R(m.back()) + " >>", outline);
    SYSTEMTIME t; GetSystemTime(&t); char iso[40], stamp[40]; snprintf(iso, 40, "%04d-%02d-%02dT%02d:%02d:%02dZ", t.wYear, t.wMonth, t.wDay, t.wHour, t.wMinute, t.wSecond); snprintf(stamp, 40, "D:%04d%02d%02d%02d%02d%02dZ", t.wYear, t.wMonth, t.wDay, t.wHour, t.wMinute, t.wSecond);
    auto join = [](const vector<wstring> &v) { wstring s; for (auto &x : v) s += (s.empty() ? L"" : L", ") + x; return s; }; wstring about = i.description.substr(0, 2000); if (!about.empty() && IS_HIGH_SURROGATE(about.back())) about.pop_back(); vector<wstring> keys = i.keywords; if (!i.rating.empty()) keys.insert(keys.begin(), L"rating:" + i.rating);
    in->put("<< /Title " + words(i.title) + " /Author " + words(join(i.artists)) + " /Subject " + words(about) + " /Keywords " + words(join(keys)) + " /Creator (SF3001) /Producer (SF3001) /CreationDate (" + stamp + ") /ModDate (" + stamp + ") >>", in->info);
    auto bag = [](const vector<wstring> &l, string k) { string s = "<rdf:" + k + ">"; for (auto &x : l) s += "<rdf:li>" + xml(x) + "</rdf:li>"; return s + "</rdf:" + k + ">"; }; auto alt = [](const wstring &x) { return "<rdf:Alt><rdf:li xml:lang=\"x-default\">" + xml(x) + "</rdf:li></rdf:Alt>"; }; string own; if (!i.rating.empty()) { own = "<c:rating>" + utf8(i.rating) + "</c:rating>"; for (auto &[k, v] : i.ratings) own += "<c:" + utf8(k) + "Pages>" + std::to_string(v) + "</c:" + utf8(k) + "Pages>"; } if (i.pool) own += "<c:pool>" + std::to_string(i.pool) + "</c:pool>"; if (!i.source.empty()) own += "<dc:source>" + xml(i.source) + "</dc:source><dc:identifier>" + xml(i.source) + "</dc:identifier>";
    string x = "<?xpacket begin=\"\xef\xbb\xbf\" id=\"W5M0MpCehiHzreSzNTczkc9d\"?><x:xmpmeta xmlns:x=\"adobe:ns:meta/\"><rdf:RDF xmlns:rdf=\"http://www.w3.org/1999/02/22-rdf-syntax-ns#\"><rdf:Description rdf:about=\"\" xmlns:dc=\"http://purl.org/dc/elements/1.1/\" xmlns:xmp=\"http://ns.adobe.com/xap/1.0/\" xmlns:pdf=\"http://ns.adobe.com/pdf/1.3/\" xmlns:c=\"urn:pool2pdf:1\">\n<dc:title>" + alt(i.title) + "</dc:title><dc:creator>" + bag(i.artists, "Seq") + "</dc:creator><dc:description>" + alt(about) + "</dc:description><dc:subject>" + bag(keys, "Bag") + "</dc:subject><pdf:Producer>SF3001</pdf:Producer><pdf:Keywords>" + xml(join(keys)) + "</pdf:Keywords><xmp:CreatorTool>SF3001</xmp:CreatorTool><xmp:CreateDate>" + iso + "</xmp:CreateDate><xmp:ModifyDate>" + iso + "</xmp:ModifyDate>" + own + "</rdf:Description></rdf:RDF></x:xmpmeta><?xpacket end=\"w\"?>";
    string extra = " /Metadata " + R(in->stream("/Type /Metadata /Subtype /XML", x.data(), x.size())); if (!i.json.empty()) { int f = in->stream("/Type /EmbeddedFile /Subtype /application#2Fjson /Params << /Size " + std::to_string(i.json.size()) + " >>", i.json.data(), i.json.size()), s = in->put("<< /Type /Filespec /F (metadata.json) /UF (metadata.json) /Desc (Everything known about each page) /AFRelationship /Data /EF << /F " + R(f) + " /UF " + R(f) + " >> >>"); extra += " /Names << /EmbeddedFiles << /Names [(metadata.json) " + R(s) + "] >> >> /AF [" + R(s) + "]"; }
    in->put("<< /Type /Catalog /Pages " + R(in->tree) + " /Outlines " + R(outline) + " /ViewerPreferences << /DisplayDocTitle true >>" + extra + " >>", in->root);
    BYTE id[16]; BCryptGenRandom(nullptr, id, 16, BCRYPT_USE_SYSTEM_PREFERRED_RNG); unsigned long long start = in->f.tellp(); in->f << "xref\n0 " << in->at.size() + 1 << "\n0000000000 65535 f \n"; for (auto a : in->at) { char l[24]; snprintf(l, 24, "%010llu 00000 n \n", a); in->f << l; } in->f << "trailer\n<< /Size " << in->at.size() + 1 << " /Root " << R(in->root) << " /Info " << R(in->info) << " /ID [<" << hexa(id, 16) << "> <" << hexa(id, 16) << ">] >>\nstartxref\n" << start << "\n%%EOF\n"; in->f.close(); return !in->f.fail();
}
wstring makeComic(const vector<wstring> &pics, const wstring &title, const wstring &to, int widest, const Part &part)
{
    ComicFile f; if (!f.open(to, widest)) return L"this PC's disk is full"; int n = 0, bad = 0; for (auto &p : pics) { if (progress.cancel) return L"stopped"; wstring e = f.add(readAll(p), L"", nullptr); if (!e.empty()) { if (e.find(L"disk") != wstring::npos) return e; bad++; } part((double)++n / pics.size()); }
    if (!f.pages()) return L"its pictures cannot be opened"; if (bad) return std::to_wstring(bad) + L" of its pages cannot be opened"; ComicInfo i; i.title = title; return f.finish(i) ? L"" : L"this PC's disk is full";
}
