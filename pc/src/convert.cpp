// Turns what the console cannot open, or would waste room on, into something it can. Everything is done by Windows' own parts.
#include "app.h"
#include <winrt/Windows.Foundation.h>
#include <winrt/Windows.Foundation.Collections.h>
#include <winrt/Windows.Storage.h>
#include <winrt/Windows.Storage.FileProperties.h>
#include <winrt/Windows.Media.MediaProperties.h>
#include <winrt/Windows.Media.Transcoding.h>
#include <shlwapi.h>
#include <wincodec.h>
#include <algorithm>
#include <filesystem>
#include <fstream>
using winrt::com_ptr; using winrt::check_hresult; namespace fs = std::filesystem; using namespace winrt::Windows;

vector<BYTE> readAll(const wstring &p) { std::ifstream f(fs::path(p), std::ios::binary | std::ios::ate); if (!f) return {}; vector<BYTE> b((size_t)f.tellg()); f.seekg(0); f.read((char *)b.data(), b.size()); return f ? b : vector<BYTE>{}; }
static com_ptr<IWICImagingFactory> factory() { com_ptr<IWICImagingFactory> f; check_hresult(CoCreateInstance(CLSID_WICImagingFactory, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(f.put()))); return f; }
bool decodePicture(const vector<BYTE> &file, Raster &r, int widest, int longest)
{
    try {
        auto f = factory(); com_ptr<IStream> in; in.attach(SHCreateMemStream(file.data(), (UINT)file.size())); if (!in) return false; com_ptr<IWICBitmapDecoder> d; check_hresult(f->CreateDecoderFromStream(in.get(), nullptr, WICDecodeMetadataCacheOnDemand, d.put())); com_ptr<IWICBitmapFrameDecode> fr; check_hresult(d->GetFrame(0, fr.put())); UINT w, h; check_hresult(fr->GetSize(&w, &h)); if (!w || !h) return false;
        int turn = 1; com_ptr<IWICMetadataQueryReader> m; if (SUCCEEDED(fr->GetMetadataQueryReader(m.put()))) for (auto q : { L"/app1/ifd/{ushort=274}", L"/ifd/{ushort=274}" }) { PROPVARIANT v; PropVariantInit(&v); if (SUCCEEDED(m->GetMetadataByName(q, &v)) && v.vt == VT_UI2) turn = v.uiVal; PropVariantClear(&v); }
        bool side = turn > 4 && turn < 9; double k = 1; if (widest) k = std::min(k, (double)widest / (side ? h : w)); if (longest) k = std::min(k, longest > 0 ? (double)longest / std::max(w, h) : -(double)longest / std::min(w, h)); UINT nw = std::max(1u, (UINT)lround(w * k)), nh = std::max(1u, (UINT)lround(h * k)); if ((double)nw * nh > 2.5e8) return false;
        com_ptr<IWICBitmapSource> s = fr; if (k < 1) { com_ptr<IWICBitmapScaler> z; check_hresult(f->CreateBitmapScaler(z.put())); check_hresult(z->Initialize(s.get(), nw, nh, WICBitmapInterpolationModeFant)); s = z; }
        com_ptr<IWICFormatConverter> c; check_hresult(f->CreateFormatConverter(c.put())); check_hresult(c->Initialize(s.get(), GUID_WICPixelFormat32bppPBGRA, WICBitmapDitherTypeNone, nullptr, 0, WICBitmapPaletteTypeCustom)); vector<BYTE> px((size_t)nw * nh * 4); check_hresult(c->CopyPixels(nullptr, nw * 4, (UINT)px.size(), px.data()));
        r.w = side ? nh : nw; r.h = side ? nw : nh; r.bgr.resize((size_t)r.w * r.h * 3); int W = nw, H = nh;
        for (int y = 0; y < r.h; y++) for (int x = 0; x < r.w; x++) { int a = x, b = y; switch (turn) { case 2: a = W - 1 - x; break; case 3: a = W - 1 - x; b = H - 1 - y; break; case 4: b = H - 1 - y; break; case 5: a = y; b = x; break; case 6: a = y; b = H - 1 - x; break; case 7: a = W - 1 - y; b = H - 1 - x; break; case 8: a = W - 1 - y; b = x; break; } const BYTE *q = &px[((size_t)b * W + a) * 4]; BYTE *o = &r.bgr[((size_t)y * r.w + x) * 3]; int under = 255 - q[3]; for (int i = 0; i < 3; i++) o[i] = (BYTE)std::min(255, q[i] + under); }
        return true;
    } catch (...) { return false; }
}
bool scaleRaster(Raster &r, int w, int h)
{
    try { auto f = factory(); com_ptr<IWICBitmap> b; check_hresult(f->CreateBitmapFromMemory(r.w, r.h, GUID_WICPixelFormat24bppBGR, r.w * 3, (UINT)r.bgr.size(), r.bgr.data(), b.put())); com_ptr<IWICBitmapScaler> z; check_hresult(f->CreateBitmapScaler(z.put())); check_hresult(z->Initialize(b.get(), w, h, WICBitmapInterpolationModeFant)); vector<BYTE> px((size_t)w * h * 3); check_hresult(z->CopyPixels(nullptr, w * 3, (UINT)px.size(), px.data())); r.w = w; r.h = h; r.bgr.swap(px); return true; } catch (...) { return false; }
}
vector<BYTE> encodePng(const Raster &r)
{
    try { auto f = factory(); com_ptr<IStream> out; check_hresult(CreateStreamOnHGlobal(nullptr, TRUE, out.put())); com_ptr<IWICBitmapEncoder> e; com_ptr<IWICBitmapFrameEncode> fr; check_hresult(f->CreateEncoder(GUID_ContainerFormatPng, nullptr, e.put())); check_hresult(e->Initialize(out.get(), WICBitmapEncoderNoCache)); check_hresult(e->CreateNewFrame(fr.put(), nullptr)); check_hresult(fr->Initialize(nullptr)); check_hresult(fr->SetSize(r.w, r.h)); WICPixelFormatGUID p = GUID_WICPixelFormat24bppBGR; check_hresult(fr->SetPixelFormat(&p)); if (p != GUID_WICPixelFormat24bppBGR) return {}; check_hresult(fr->WritePixels(r.h, r.w * 3, (UINT)r.bgr.size(), (BYTE *)r.bgr.data())); check_hresult(fr->Commit()); check_hresult(e->Commit());
        HGLOBAL g; check_hresult(GetHGlobalFromStream(out.get(), &g)); STATSTG st; check_hresult(out->Stat(&st, STATFLAG_NONAME)); vector<BYTE> b((size_t)st.cbSize.QuadPart); memcpy(b.data(), GlobalLock(g), b.size()); GlobalUnlock(g); return b; } catch (...) { return {}; }
}
vector<BYTE> encodeJpeg(const Raster &r, float quality, bool fine, bool grey)
{
    try {
        auto f = factory(); com_ptr<IStream> out; check_hresult(CreateStreamOnHGlobal(nullptr, TRUE, out.put())); com_ptr<IWICBitmapEncoder> e; com_ptr<IWICBitmapFrameEncode> fr; com_ptr<IPropertyBag2> bag; check_hresult(f->CreateEncoder(GUID_ContainerFormatJpeg, nullptr, e.put())); check_hresult(e->Initialize(out.get(), WICBitmapEncoderNoCache)); check_hresult(e->CreateNewFrame(fr.put(), bag.put()));
        PROPBAG2 o[2] = {}; VARIANT v[2]; o[0].pstrName = (LPOLESTR)L"ImageQuality"; v[0].vt = VT_R4; v[0].fltVal = quality; o[1].pstrName = (LPOLESTR)L"JpegYCrCbSubsampling"; v[1].vt = VT_UI1; v[1].bVal = fine ? WICJpegYCrCbSubsampling444 : WICJpegYCrCbSubsampling420; bag->Write(2, o, v);
        check_hresult(fr->Initialize(bag.get())); check_hresult(fr->SetSize(r.w, r.h)); WICPixelFormatGUID p = grey ? GUID_WICPixelFormat8bppGray : GUID_WICPixelFormat24bppBGR; check_hresult(fr->SetPixelFormat(&p)); vector<BYTE> one; if (grey) { one.resize((size_t)r.w * r.h); for (size_t i = 0; i < one.size(); i++) one[i] = r.bgr[i * 3 + 1]; } check_hresult(grey ? fr->WritePixels(r.h, r.w, (UINT)one.size(), one.data()) : fr->WritePixels(r.h, r.w * 3, (UINT)r.bgr.size(), (BYTE *)r.bgr.data())); check_hresult(fr->Commit()); check_hresult(e->Commit());
        HGLOBAL g; check_hresult(GetHGlobalFromStream(out.get(), &g)); STATSTG st; check_hresult(out->Stat(&st, STATFLAG_NONAME)); vector<BYTE> b((size_t)st.cbSize.QuadPart); memcpy(b.data(), GlobalLock(g), b.size()); GlobalUnlock(g); return b;
    } catch (...) { return {}; }
}
wstring makePicture(const wstring &from, const wstring &to, int longest)
{
    Raster r; auto b = readAll(from); if (b.empty()) return L"it could not be read"; if (!decodePicture(b, r, 0, longest)) return L"Windows on this PC cannot open that kind of picture";
    auto j = encodeJpeg(r, .88f, false); if (j.empty()) return L"it could not be converted"; std::ofstream o(fs::path(to), std::ios::binary); o.write((const char *)j.data(), j.size()); return o.flush() ? L"" : L"this PC's disk is full";
}
static const int COVER_SIDE = 300;      // the console shows 270 x 270 and reads anything larger more slowly
wstring makeCover(const wstring &from, vector<BYTE> &jpeg) { auto b = readAll(from); if (b.empty()) return L"it could not be read"; Raster r; return decodePicture(b, r, 0, -COVER_SIDE) ? coverOfRaster(r, jpeg) : L"Windows on this PC cannot open that kind of picture"; }
wstring coverOfRaster(Raster &r, vector<BYTE> &jpeg)
{
    const int side = COVER_SIDE; Raster o; if (int s = std::min(r.w, r.h); s > side && !scaleRaster(r, (int)lround((double)r.w * side / s), (int)lround((double)r.h * side / s))) return L"it could not be converted"; int n = std::min({ side, r.w, r.h }), x = (r.w - n) / 2, y = (r.h - n) / 2;
    o.w = o.h = n; o.bgr.resize((size_t)n * n * 3); for (int i = 0; i < n; i++) memcpy(&o.bgr[(size_t)i * n * 3], &r.bgr[((size_t)(y + i) * r.w + x) * 3], (size_t)n * 3); jpeg = encodeJpeg(o, .9f, false); return jpeg.empty() ? L"it could not be converted" : L"";
}

// ---- films and songs
FilmFacts filmFacts(const wstring &path)
{
    FilmFacts f; try { auto file = Storage::StorageFile::GetFileFromPathAsync(path).get(); auto v = file.Properties().GetVideoPropertiesAsync().get(); f.w = v.Width(); f.h = v.Height(); f.seconds = std::chrono::duration<double>(v.Duration()).count(); f.known = f.w > 0; auto p = Media::MediaProperties::MediaEncodingProfile::CreateFromFileAsync(file).get(); if (p.Video()) { f.codec = p.Video().Subtype(); CharUpperBuffW(f.codec.data(), (DWORD)f.codec.size()); auto r = p.Video().FrameRate(); if (r.Denominator()) f.rate = (double)r.Numerator() / r.Denominator(); } } catch (...) {}
    return f;
}
static wstring transcode(const Storage::StorageFile &in, const wstring &to, const Media::MediaProperties::MediaEncodingProfile &p, const Part &part, bool video)
{
    using namespace Media::Transcoding; fs::path t(to); auto dir = Storage::StorageFolder::GetFolderFromPathAsync(t.parent_path().wstring()).get(); auto out = dir.CreateFileAsync(t.filename().wstring(), Storage::CreationCollisionOption::ReplaceExisting).get();
    for (bool chip : { true, false }) {      // the graphics chip first, then the slower sure way
        MediaTranscoder m; m.HardwareAccelerationEnabled(chip); m.AlwaysReencode(true); if (video) m.VideoProcessingAlgorithm(MediaVideoProcessingAlgorithm::Default); auto r = m.PrepareFileTranscodeAsync(in, out, p).get();
        if (!r.CanTranscode()) { if (chip) continue; return r.FailureReason() == TranscodeFailureReason::CodecNotFound ? L"Windows on this PC cannot open that kind of file" : L"it could not be converted"; }
        auto op = r.TranscodeAsync(); std::atomic<double> at{ 0 }; op.Progress([&](auto &&, double d) { at = d; }); HANDLE done = CreateEventW(nullptr, TRUE, FALSE, nullptr); op.Completed([done](auto &&, auto &&) { SetEvent(done); });
        while (WaitForSingleObject(done, 150) == WAIT_TIMEOUT) { part(at / 100); if (progress.cancel) { op.Cancel(); WaitForSingleObject(done, 10000); break; } }
        auto st = op.Status(); HRESULT e = op.ErrorCode(); CloseHandle(done); if (progress.cancel) return L"stopped"; if (st == Foundation::AsyncStatus::Completed) return L""; if (e == HRESULT_FROM_WIN32(ERROR_DISK_FULL)) return L"this PC's disk is full"; if (!chip) return L"it could not be converted";
    }
    return L"it could not be converted";
}
SongFacts songFacts(const wstring &path)
{
    SongFacts f; try { auto file = Storage::StorageFile::GetFileFromPathAsync(path).get(); f.seconds = std::chrono::duration<double>(file.Properties().GetMusicPropertiesAsync().get().Duration()).count(); auto a = Media::MediaProperties::MediaEncodingProfile::CreateFromFileAsync(file).get().Audio(); if (a) { f.hertz = a.SampleRate(); f.channels = a.ChannelCount(); } } catch (...) {} return f;
}
void filmSize(const FilmFacts &f, bool least, int &w, int &h, double &fps, unsigned &video, unsigned &sound)      // what it becomes. The screen has 854 x 480 points
{
    double a = least ? 640 : 854, b = least ? 360 : 480; w = f.w ? f.w : 854; h = f.h ? f.h : 480; double k = std::min({ 1.0, a / std::max(w, h), b / std::min(w, h) });
    w = std::max(16, (int)lround(w * k / 2) * 2); h = std::max(16, (int)lround(h * k / 2) * 2); fps = f.rate > 1 && f.rate < 500 ? f.rate : 30; while (fps > 31) fps /= 2; video = (unsigned)(least ? std::clamp(w * h * fps * .11, 200000., 700000.) : std::clamp(w * h * fps * .125, 300000., 1600000.)); sound = least ? 96000 : 128000;
}
wstring makeFilm(const wstring &from, const wstring &to, const Part &part, bool least)
{
    try {
        using namespace Media::MediaProperties; FilmFacts f = filmFacts(from); auto in = Storage::StorageFile::GetFileFromPathAsync(from).get(); auto p = MediaEncodingProfile::CreateMp4(VideoEncodingQuality::Wvga); auto v = p.Video(); int nw, nh; double fps; unsigned bits, sound; filmSize(f, least, nw, nh, fps, bits, sound); v.Width(nw); v.Height(nh); v.PixelAspectRatio().Numerator(1); v.PixelAspectRatio().Denominator(1);
        v.FrameRate().Numerator((uint32_t)lround(fps * 1000)); v.FrameRate().Denominator(1000); v.Bitrate(bits); v.ProfileId(H264ProfileIds::Main());
        p.Audio(AudioEncodingProperties::CreateAac(48000, 2, sound)); return transcode(in, to, p, part, true);
    } catch (...) { return L"it could not be converted"; }
}
vector<BYTE> id3Parts(const wstring &path, vector<BYTE> *picture)      // the names in front of an MP3 without its pictures, ready for another file. Windows does not read the newer kind (2.4) well
{
    std::ifstream f(fs::path(path), std::ios::binary); BYTE h[10]; if (!f.read((char *)h, 10) || memcmp(h, "ID3", 3) || h[3] < 2 || h[3] > 4 || h[5] & 0xc0) return {}; size_t n = (h[6] & 127) << 21 | (h[7] & 127) << 14 | (h[8] & 127) << 7 | (h[9] & 127); if (n > 60 << 20) return {}; vector<BYTE> b(n), o(h, h + 10); if (!f.read((char *)b.data(), n)) return {}; o[5] = 0;
    size_t z = h[3] == 2 ? 6 : 10; int best = -1; for (size_t i = 0; i + z < n && b[i]; ) {
        const BYTE *t = &b[i]; size_t l = z == 6 ? t[3] << 16 | t[4] << 8 | t[5] : h[3] == 4 ? (t[4] & 127) << 21 | (t[5] & 127) << 14 | (t[6] & 127) << 7 | (t[7] & 127) : (size_t)t[4] << 24 | t[5] << 16 | t[6] << 8 | t[7]; if (l > n - i - z) return {}; bool pic = !memcmp(t, z == 6 ? "PIC" : "APIC", z == 6 ? 3 : 4);
        if (!pic) o.insert(o.end(), t, t + z + l); else if (picture && l > 20 && !(z == 10 && t[9])) { const BYTE *p = t + z, *e = p + l, *q = p + 1; if (z == 6) q += 3; else { while (q < e && *q) q++; q++; } int kind = q < e ? *q : 0; q++; if (*p == 1 || *p == 2) { while (q + 1 < e && (q[0] || q[1])) q += 2; q += 2; } else { while (q < e && *q) q++; q++; } if (q < e && (best < 0 || (kind == 3 && best != 3))) { picture->assign(q, e); best = kind; } } i += z + l; }      // 3: the front
    size_t m = o.size() - 10; for (int k = 0; k < 4; k++) o[6 + k] = (BYTE)(m >> (21 - 7 * k) & 127); return m ? o : vector<BYTE>();
}
static void putNames(const wstring &to, const vector<BYTE> &names)
{
    auto b = readAll(to); if (b.size() < 100) return; size_t at = 0; if (!memcmp(b.data(), "ID3", 3)) at = 10 + ((b[6] & 127) << 21 | (b[7] & 127) << 14 | (b[8] & 127) << 7 | (b[9] & 127)); if (at >= b.size()) return;
    wstring t = to + L".tag"; { std::ofstream o(fs::path(t), std::ios::binary); o.write((char *)names.data(), names.size()); o.write((char *)b.data() + at, b.size() - at); o.close(); if (o.fail()) { DeleteFileW(t.c_str()); return; } } for (int i = 0; i < 25 && !MoveFileExW(t.c_str(), to.c_str(), MOVEFILE_REPLACE_EXISTING); i++) Sleep(200); DeleteFileW(t.c_str());
}
static void keepNames(const wstring &from, const wstring &to) { if (_wcsicmp(fs::path(from).extension().c_str(), L".mp3")) return; auto names = id3Parts(from, nullptr); if (!names.empty()) putNames(to, names); }
void nameSong(const wstring &path, const wstring &title, const wstring &artist, const wstring &album, const vector<BYTE> &jpeg)
{
    vector<BYTE> o = { 'I', 'D', '3', 3, 0, 0, 0, 0, 0, 0 }; auto frame = [&](const char *id, const vector<BYTE> &b) { o.insert(o.end(), id, id + 4); for (int k = 24; k >= 0; k -= 8) o.push_back((BYTE)(b.size() >> k)); o.push_back(0); o.push_back(0); o.insert(o.end(), b.begin(), b.end()); };
    auto words = [&](const char *id, const wstring &s) { if (s.empty()) return; vector<BYTE> b = { 1, 0xff, 0xfe }; for (wchar_t c : s) b.push_back((BYTE)c), b.push_back((BYTE)(c >> 8)); frame(id, b); }; words("TIT2", title); words("TPE1", artist); words("TALB", album);
    if (!jpeg.empty()) { static const char head[] = "\0image/jpeg\0\3"; vector<BYTE> b(head, head + sizeof head); b.insert(b.end(), jpeg.begin(), jpeg.end()); frame("APIC", b); } size_t m = o.size() - 10; if (!m) return; for (int k = 0; k < 4; k++) o[6 + k] = (BYTE)(m >> (21 - 7 * k) & 127); putNames(path, o);
}
// ---- picture and sound, which YouTube sends apart, into one plain MP4. The pictures and the sound are copied as they are.
// Not with Media Foundation: it finds no pictures at all in some of YouTube's files
namespace { struct Mp4 {
    using Bytes = vector<BYTE>; struct One { unsigned long long at; unsigned size, len; int shift; bool key; }; struct Bad {};      // one picture, or one bit of sound: where it is, how long it lasts, how much later it is shown
    std::ifstream f; unsigned long long size = 0; Bytes kind; unsigned scale = 0, w = 0, h = 0; long long skip = -1; vector<One> all; unsigned long long length = 0;
    static unsigned n4(const Bytes &b, size_t o) { if (o + 4 > b.size()) throw Bad(); return (unsigned)b[o] << 24 | b[o + 1] << 16 | b[o + 2] << 8 | b[o + 3]; }
    static unsigned long long n8(const Bytes &b, size_t o) { return (unsigned long long)n4(b, o) << 32 | n4(b, o + 4); }
    static vector<std::pair<unsigned, Bytes>> parts(const Bytes &b, size_t o = 0) { vector<std::pair<unsigned, Bytes>> r; while (o + 8 <= b.size()) { size_t n = n4(b, o); if (n < 8 || n > b.size() - o) throw Bad(); r.push_back({ n4(b, o + 4), Bytes(b.begin() + o + 8, b.begin() + o + n) }); o += n; } return r; }
    static Bytes one(const Bytes &b, unsigned k) { for (auto &x : parts(b)) if (x.first == k) return x.second; return {}; }
    void fragment(const Bytes &b, unsigned long long start, unsigned id, const unsigned (&usual)[3])
    {
        for (auto &t : parts(b)) if (t.first == 'traf') { Bytes hd = one(t.second, 'tfhd'), dt = one(t.second, 'tfdt'); unsigned fl = n4(hd, 0), d[3] = { usual[0], usual[1], usual[2] }; if (n4(hd, 4) != id) continue; size_t o = 8; unsigned long long base = start; if (fl & 1) base = n8(hd, o), o += 8; if (fl & 2) o += 4; for (int k = 0; k < 3; k++) if (fl & 8 << k) d[k] = n4(hd, o), o += 4;
            if (!dt.empty()) { unsigned long long at = n4(dt, 0) >> 24 ? n8(dt, 4) : n4(dt, 4); if (!all.empty() && at > length && at - length < 1u << 30) all.back().len += (unsigned)(at - length), length = at; }      // a gap: the last one lasts longer
            unsigned long long at = base; for (auto &r : parts(t.second)) if (r.first == 'trun') { const Bytes &q = r.second; unsigned g = n4(q, 0), n = n4(q, 4), first = 0; o = 8; if (g & 1) at = base + (int)n4(q, o), o += 4; if (g & 4) first = n4(q, o), o += 4; if (all.size() + n > 20000000) throw Bad();
                for (unsigned i = 0; i < n; i++) { One x = { at, d[1], d[0], 0, true }; unsigned z = d[2]; if (g & 0x100) x.len = n4(q, o), o += 4; if (g & 0x200) x.size = n4(q, o), o += 4; if (g & 0x400) z = n4(q, o), o += 4; if (g & 0x800) x.shift = (int)n4(q, o), o += 4; if (!i && g & 4) z = first; x.key = !(z & 0x10000); if (x.at > size || x.size > size - x.at) throw Bad(); at += x.size; length += x.len; all.push_back(x); } } }
    }
    void open(const wstring &path)
    {
        f.open(fs::path(path), std::ios::binary); if (!f) throw Bad(); f.seekg(0, std::ios::end); size = (unsigned long long)f.tellg(); unsigned id = 0, usual[3] = {}; for (unsigned long long o = 0; o + 8 <= size;) { Bytes b(16); f.seekg(o); f.read((char *)b.data(), std::min(16ull, size - o)); f.clear(); unsigned long long n = n4(b, 0), head = 8; unsigned k = n4(b, 4); if (n == 1) n = n8(b, 8), head = 16; if (!n) n = size - o; if (n < head || n > size - o) throw Bad();
            if (k == 'moov' || k == 'moof') { if (n > 64 << 20) throw Bad(); Bytes m((size_t)(n - head)); f.seekg(o + head); f.read((char *)m.data(), m.size()); if (!f) throw Bad(); if (k == 'moof') { if (!scale) throw Bad(); fragment(m, o, id, usual); }
                else { Bytes t = one(m, 'trak'), hd = one(t, 'tkhd'), md = one(t, 'mdia'), l = one(md, 'mdhd'), ed = one(one(t, 'edts'), 'elst'), x = one(one(m, 'mvex'), 'trex'); bool big = n4(hd, 0) >> 24; id = n4(hd, big ? 20 : 12); w = n4(hd, hd.size() - 8), h = n4(hd, hd.size() - 4); scale = n4(l, n4(l, 0) >> 24 ? 20 : 12); kind = one(one(one(md, 'minf'), 'stbl'), 'stsd'); if (!scale || kind.empty()) throw Bad(); for (int i = 0; i < 3; i++) usual[i] = n4(x, 12 + 4 * i);
                    if (!ed.empty()) { bool e8 = n4(ed, 0) >> 24; size_t q = 8; for (unsigned i = n4(ed, 4); i-- && q + (e8 ? 20 : 12) <= ed.size(); q += e8 ? 20 : 12) { long long at = e8 ? (long long)n8(ed, q + 8) : (int)n4(ed, q + 4); if (at >= 0) { skip = at; break; } } } } }
            o += n; } if (all.empty()) throw Bad();
    }
}; }
wstring joinFilm(const wstring &picture, const wstring &sound, const wstring &to, const Part &part)
{
    try {
        using Bytes = Mp4::Bytes; Mp4 m[2]; m[0].open(picture); m[1].open(sound); struct Run { int k; size_t from, n; }; vector<Run> runs; vector<unsigned long long> starts[2]; vector<size_t> many[2]; unsigned long long data = 0;
        { size_t i[2] = {}; unsigned long long t[2] = {}; while (i[0] < m[0].all.size() || i[1] < m[1].all.size()) { int k = i[1] >= m[1].all.size() || (i[0] < m[0].all.size() && (double)t[0] / m[0].scale <= (double)t[1] / m[1].scale) ? 0 : 1; auto &q = m[k]; size_t from = i[k]; unsigned long long t0 = t[k]; starts[k].push_back(data); while (i[k] < q.all.size() && t[k] - t0 < q.scale / 2) data += q.all[i[k]].size, t[k] += q.all[i[k]++].len; runs.push_back({ k, from, i[k] - from }); many[k].push_back(i[k] - from); } }      // half a second of the one, half a second of the other
        bool far_ = data > 0xf0000000ull; auto u4 = [](Bytes &b, unsigned long long v) { for (int k = 24; k >= 0; k -= 8) b.push_back((BYTE)(v >> k)); }; auto list = [&](std::initializer_list<unsigned> v) { Bytes b; for (unsigned x : v) u4(b, x); return b; }; auto box = [&](unsigned k, std::initializer_list<Bytes> in) { Bytes b; size_t n = 8; for (auto &x : in) n += x.size(); u4(b, n); u4(b, k); for (auto &x : in) b.insert(b.end(), x.begin(), x.end()); return b; };
        auto pairs = [&](unsigned k, unsigned head, auto get, const vector<Mp4::One> &all) { Bytes b; unsigned n = 0, count = 0, v = 0; for (auto &x : all) { unsigned z = get(x); if (count && z == v) { count++; continue; } if (count) u4(b, count), u4(b, v), n++; v = z; count = 1; } u4(b, count); u4(b, v); return box(k, { list({ head, n + 1 }), b }); };
        auto ms = [&](int k) { long long at = 0, end = 0; for (auto &x : m[k].all) end = std::max(end, at + x.shift + x.len), at += x.len; return (unsigned)((std::max(0ll, end - std::max(0ll, m[k].skip)) * 1000 + m[k].scale - 1) / m[k].scale); };      // until the last picture has been shown, and they are not stored in the order they are shown
        for (auto &q : m) if (q.length >> 32) return L"it is far too long"; const Bytes file = box('ftyp', { list({ 'isom', 512, 'isom', 'iso2', 'avc1', 'mp41' }) });
        auto trak = [&](int k, unsigned long long base) {
            auto &q = m[k]; Bytes sizes, keys, where, runsOf; unsigned nk = 0, nr = 0; for (size_t i = 0; i < q.all.size(); i++) { u4(sizes, q.all[i].size); if (q.all[i].key) u4(keys, i + 1), nk++; } size_t last = 0; for (size_t i = 0; i < many[k].size(); i++) if (many[k][i] != last) { u4(runsOf, i + 1); u4(runsOf, last = many[k][i]); u4(runsOf, 1); nr++; } for (auto x : starts[k]) { if (far_) u4(where, (x + base) >> 32); u4(where, x + base); } bool later = false, before = false; for (auto &x : q.all) later |= x.shift != 0, before |= x.shift < 0; unsigned n = (unsigned)q.all.size();
            Bytes table = box('stbl', { box('stsd', { q.kind }), pairs('stts', 0, [](auto &x) { return x.len; }, q.all), later ? pairs('ctts', before ? 1u << 24 : 0u, [](auto &x) { return (unsigned)x.shift; }, q.all) : Bytes(), nk < n ? box('stss', { list({ 0, nk }), keys }) : Bytes(), box('stsc', { list({ 0, nr }), runsOf }), box('stsz', { list({ 0, 0, n }), sizes }), box(far_ ? 'co64' : 'stco', { list({ 0, (unsigned)starts[k].size() }), where }) });
            return box('trak', { box('tkhd', { list({ 3, 0, 0, (unsigned)k + 1, 0, ms(k), 0, 0, 0, k ? 0x01000000u : 0u, 0x10000, 0, 0, 0, 0x10000, 0, 0, 0, 0x40000000, k ? 0u : q.w, k ? 0u : q.h }) }), q.skip >= 0 ? box('edts', { box('elst', { list({ 0, 1, ms(k), (unsigned)q.skip, 0x10000 }) }) }) : Bytes(),
                box('mdia', { box('mdhd', { list({ 0, 0, 0, q.scale, (unsigned)q.length, 0x55c40000 }) }), box('hdlr', { list({ 0, 0, k ? (unsigned)'soun' : (unsigned)'vide', 0, 0, 0 }), Bytes(1) }), box('minf', { k ? box('smhd', { list({ 0, 0 }) }) : box('vmhd', { list({ 1, 0, 0 }) }), box('dinf', { box('dref', { list({ 0, 1 }), box('url ', { list({ 1 }) }) }) }), table }) }) }); };
        auto head = [&](unsigned long long base) { return box('moov', { box('mvhd', { list({ 0, 0, 0, 1000, std::max(ms(0), ms(1)), 0x10000, 0x01000000, 0, 0, 0x10000, 0, 0, 0, 0x10000, 0, 0, 0, 0x40000000, 0, 0, 0, 0, 0, 0, 3 }) }), trak(0, base), trak(1, base) }); };
        Bytes lead; if (far_) { lead = list({ 1, 'mdat' }); u4(lead, (data + 16) >> 32); u4(lead, data + 16); } else { u4(lead, data + 8); u4(lead, 'mdat'); } Bytes h = head(0); h = head(file.size() + h.size() + lead.size()); std::ofstream o(fs::path(to), std::ios::binary); auto put = [&](const Bytes &b) { o.write((const char *)b.data(), b.size()); }; put(file); put(h); put(lead); unsigned long long gone = 0; Bytes b;
        for (auto &r : runs) { if (progress.cancel) return L"stopped"; auto &q = m[r.k]; for (size_t i = r.from; i < r.from + r.n;) { unsigned long long at = q.all[i].at, n = 0; for (; i < r.from + r.n && q.all[i].at == at + n; i++) n += q.all[i].size; b.resize((size_t)n); q.f.seekg(at); q.f.read((char *)b.data(), n); if (!q.f) throw Mp4::Bad(); put(b); gone += n; } part((double)gone / std::max(1ull, data)); if (!o) return L"this PC's disk is full"; }
        o.close(); return o.fail() ? L"this PC's disk is full" : L"";
    } catch (...) { return L"picture and sound could not be put together"; }
}
wstring makeSong(const wstring &from, const wstring &to, const Part &part, int kbps)
{
    try {
        using namespace Media::MediaProperties; auto in = Storage::StorageFile::GetFileFromPathAsync(from).get(); auto p = MediaEncodingProfile::CreateMp3(AudioEncodingQuality::High); if (kbps) { SongFacts f = songFacts(from); p.Audio(AudioEncodingProperties::CreateMp3(f.hertz && f.hertz % 48000 == 0 ? 48000 : 44100, f.channels == 1 ? 1 : 2, (f.channels == 1 ? kbps * 4 / 7 / 16 * 16 : kbps) * 1000)); } wstring e = transcode(in, to, p, part, false); if (!e.empty()) return e;
        try { auto a = in.Properties().GetMusicPropertiesAsync().get(), b = Storage::StorageFile::GetFileFromPathAsync(to).get().Properties().GetMusicPropertiesAsync().get(); if (b.Title().empty()) { b.Title(a.Title()); b.Artist(a.Artist()); b.Album(a.Album()); b.AlbumArtist(a.AlbumArtist()); b.TrackNumber(a.TrackNumber()); b.SavePropertiesAsync().get(); } } catch (...) {}      // names are a nicety
        keepNames(from, to);
        return L"";
    } catch (...) { return L"it could not be converted"; }
}

// ---- comic archives: zip, rar, 7z and tar, opened by the tar.exe that comes with Windows
wstring unpack(const wstring &archive, const wstring &folder)
{
    std::error_code e; fs::create_directories(folder, e); wstring near_ = folder + L"\\archive.bin"; if (!CreateHardLinkW(near_.c_str(), archive.c_str(), nullptr) && !CopyFileW(archive.c_str(), near_.c_str(), TRUE)) return errorText(GetLastError());      // a plain name: tar does not take every letter
    wchar_t sys[MAX_PATH]; GetSystemDirectoryW(sys, MAX_PATH); wstring exe = wstring(sys) + L"\\tar.exe", cmd = L"tar.exe -xf archive.bin"; STARTUPINFOW si = { sizeof si }; PROCESS_INFORMATION pi; HANDLE job = CreateJobObjectW(nullptr, nullptr); JOBOBJECT_EXTENDED_LIMIT_INFORMATION li = {}; li.BasicLimitInformation.LimitFlags = JOB_OBJECT_LIMIT_KILL_ON_JOB_CLOSE; SetInformationJobObject(job, JobObjectExtendedLimitInformation, &li, sizeof li);
    if (!CreateProcessW(exe.c_str(), cmd.data(), nullptr, nullptr, FALSE, CREATE_NO_WINDOW | CREATE_SUSPENDED, nullptr, folder.c_str(), &si, &pi)) { CloseHandle(job); return L"this Windows has no program to open archives"; }
    AssignProcessToJobObject(job, pi.hProcess); ResumeThread(pi.hThread); bool big = false; while (WaitForSingleObject(pi.hProcess, 200) == WAIT_TIMEOUT) { if (progress.cancel) break; unsigned long long n = 0; std::error_code q; for (fs::recursive_directory_iterator i(folder, q), end; !q && i != end; i.increment(q)) { std::error_code z; auto s = i->file_size(z); if (!z) n += s; } if (n > 6ull << 30) { big = true; break; } }
    DWORD code = 1; GetExitCodeProcess(pi.hProcess, &code); CloseHandle(job); WaitForSingleObject(pi.hProcess, 5000); CloseHandle(pi.hThread); CloseHandle(pi.hProcess); DeleteFileW(near_.c_str()); if (progress.cancel) return L"stopped"; return big ? L"it is far too large inside" : code ? L"the archive is damaged or locked with a password" : L"";
}
