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
        bool side = turn > 4 && turn < 9; double k = 1; if (widest) k = std::min(k, (double)widest / (side ? h : w)); if (longest) k = std::min(k, (double)longest / std::max(w, h)); UINT nw = std::max(1u, (UINT)lround(w * k)), nh = std::max(1u, (UINT)lround(h * k)); if ((double)nw * nh > 2.5e8) return false;
        com_ptr<IWICBitmapSource> s = fr; if (k < 1) { com_ptr<IWICBitmapScaler> z; check_hresult(f->CreateBitmapScaler(z.put())); check_hresult(z->Initialize(s.get(), nw, nh, WICBitmapInterpolationModeFant)); s = z; }
        com_ptr<IWICFormatConverter> c; check_hresult(f->CreateFormatConverter(c.put())); check_hresult(c->Initialize(s.get(), GUID_WICPixelFormat32bppPBGRA, WICBitmapDitherTypeNone, nullptr, 0, WICBitmapPaletteTypeCustom)); vector<BYTE> px((size_t)nw * nh * 4); check_hresult(c->CopyPixels(nullptr, nw * 4, (UINT)px.size(), px.data()));
        r.w = side ? nh : nw; r.h = side ? nw : nh; r.bgr.resize((size_t)r.w * r.h * 3); int W = nw, H = nh;
        for (int y = 0; y < r.h; y++) for (int x = 0; x < r.w; x++) { int a = x, b = y; switch (turn) { case 2: a = W - 1 - x; break; case 3: a = W - 1 - x; b = H - 1 - y; break; case 4: b = H - 1 - y; break; case 5: a = y; b = x; break; case 6: a = y; b = H - 1 - x; break; case 7: a = W - 1 - y; b = H - 1 - x; break; case 8: a = W - 1 - y; b = x; break; } const BYTE *q = &px[((size_t)b * W + a) * 4]; BYTE *o = &r.bgr[((size_t)y * r.w + x) * 3]; int under = 255 - q[3]; for (int i = 0; i < 3; i++) o[i] = (BYTE)std::min(255, q[i] + under); }
        return true;
    } catch (...) { return false; }
}
vector<BYTE> encodeJpeg(const Raster &r, float quality, bool fine)
{
    try {
        auto f = factory(); com_ptr<IStream> out; check_hresult(CreateStreamOnHGlobal(nullptr, TRUE, out.put())); com_ptr<IWICBitmapEncoder> e; com_ptr<IWICBitmapFrameEncode> fr; com_ptr<IPropertyBag2> bag; check_hresult(f->CreateEncoder(GUID_ContainerFormatJpeg, nullptr, e.put())); check_hresult(e->Initialize(out.get(), WICBitmapEncoderNoCache)); check_hresult(e->CreateNewFrame(fr.put(), bag.put()));
        PROPBAG2 o[2] = {}; VARIANT v[2]; o[0].pstrName = (LPOLESTR)L"ImageQuality"; v[0].vt = VT_R4; v[0].fltVal = quality; o[1].pstrName = (LPOLESTR)L"JpegYCrCbSubsampling"; v[1].vt = VT_UI1; v[1].bVal = fine ? WICJpegYCrCbSubsampling444 : WICJpegYCrCbSubsampling420; bag->Write(2, o, v);
        check_hresult(fr->Initialize(bag.get())); check_hresult(fr->SetSize(r.w, r.h)); WICPixelFormatGUID p = GUID_WICPixelFormat24bppBGR; check_hresult(fr->SetPixelFormat(&p)); check_hresult(fr->WritePixels(r.h, r.w * 3, (UINT)r.bgr.size(), (BYTE *)r.bgr.data())); check_hresult(fr->Commit()); check_hresult(e->Commit());
        HGLOBAL g; check_hresult(GetHGlobalFromStream(out.get(), &g)); STATSTG st; check_hresult(out->Stat(&st, STATFLAG_NONAME)); vector<BYTE> b((size_t)st.cbSize.QuadPart); memcpy(b.data(), GlobalLock(g), b.size()); GlobalUnlock(g); return b;
    } catch (...) { return {}; }
}
wstring makePicture(const wstring &from, const wstring &to, int longest)
{
    Raster r; auto b = readAll(from); if (b.empty()) return L"it could not be read"; if (!decodePicture(b, r, 0, longest)) return L"Windows on this PC cannot open that kind of picture";
    auto j = encodeJpeg(r, .88f, false); if (j.empty()) return L"it could not be converted"; std::ofstream o(fs::path(to), std::ios::binary); o.write((const char *)j.data(), j.size()); return o.flush() ? L"" : L"this PC's disk is full";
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
wstring makeFilm(const wstring &from, const wstring &to, const Part &part)
{
    try {
        using namespace Media::MediaProperties; FilmFacts f = filmFacts(from); auto in = Storage::StorageFile::GetFileFromPathAsync(from).get(); auto p = MediaEncodingProfile::CreateMp4(VideoEncodingQuality::Wvga); auto v = p.Video(); int w = f.w ? f.w : 854, h = f.h ? f.h : 480;
        double k = std::min({ 1.0, 854.0 / std::max(w, h), 480.0 / std::min(w, h) }); int nw = std::max(16, (int)lround(w * k / 2) * 2), nh = std::max(16, (int)lround(h * k / 2) * 2); v.Width(nw); v.Height(nh); v.PixelAspectRatio().Numerator(1); v.PixelAspectRatio().Denominator(1);
        double fps = f.rate > 1 && f.rate < 500 ? f.rate : 30; while (fps > 31) fps /= 2; v.FrameRate().Numerator((uint32_t)lround(fps * 1000)); v.FrameRate().Denominator(1000); v.Bitrate((uint32_t)std::clamp(nw * nh * fps * .125, 300000., 1600000.)); v.ProfileId(H264ProfileIds::Main());
        p.Audio(AudioEncodingProperties::CreateAac(48000, 2, 128000)); return transcode(in, to, p, part, true);
    } catch (...) { return L"it could not be converted"; }
}
wstring makeSong(const wstring &from, const wstring &to, const Part &part)
{
    try {
        using namespace Media::MediaProperties; auto in = Storage::StorageFile::GetFileFromPathAsync(from).get(); auto p = MediaEncodingProfile::CreateMp3(AudioEncodingQuality::High); wstring e = transcode(in, to, p, part, false); if (!e.empty()) return e;
        try { auto a = in.Properties().GetMusicPropertiesAsync().get(), b = Storage::StorageFile::GetFileFromPathAsync(to).get().Properties().GetMusicPropertiesAsync().get(); if (b.Title().empty()) { b.Title(a.Title()); b.Artist(a.Artist()); b.Album(a.Album()); b.AlbumArtist(a.AlbumArtist()); b.TrackNumber(a.TrackNumber()); b.SavePropertiesAsync().get(); } } catch (...) {}      // names are a nicety
        return L"";
    } catch (...) { return L"it could not be converted"; }
}

// ---- comic archives: zip, rar, 7z and tar, opened by the tar.exe that comes with Windows
wstring unpack(const wstring &archive, const wstring &folder)
{
    std::error_code e; fs::create_directories(folder, e); wstring near_ = folder + L"\\archive.bin"; if (!CreateHardLinkW(near_.c_str(), archive.c_str(), nullptr) && !CopyFileW(archive.c_str(), near_.c_str(), TRUE)) return errorText(GetLastError());      // a plain name: tar does not take every letter
    wchar_t sys[MAX_PATH]; GetSystemDirectoryW(sys, MAX_PATH); wstring exe = wstring(sys) + L"\\tar.exe", cmd = L"tar.exe -xf archive.bin"; STARTUPINFOW si = { sizeof si }; PROCESS_INFORMATION pi; HANDLE job = CreateJobObjectW(nullptr, nullptr); JOBOBJECT_EXTENDED_LIMIT_INFORMATION li = {}; li.BasicLimitInformation.LimitFlags = JOB_OBJECT_LIMIT_KILL_ON_JOB_CLOSE; SetInformationJobObject(job, JobObjectExtendedLimitInformation, &li, sizeof li);
    if (!CreateProcessW(exe.c_str(), cmd.data(), nullptr, nullptr, FALSE, CREATE_NO_WINDOW | CREATE_SUSPENDED, nullptr, folder.c_str(), &si, &pi)) { CloseHandle(job); return L"this Windows has no program to open comic archives"; }
    AssignProcessToJobObject(job, pi.hProcess); ResumeThread(pi.hThread); bool big = false; while (WaitForSingleObject(pi.hProcess, 200) == WAIT_TIMEOUT) { if (progress.cancel) break; unsigned long long n = 0; std::error_code q; for (fs::recursive_directory_iterator i(folder, q), end; !q && i != end; i.increment(q)) { std::error_code z; auto s = i->file_size(z); if (!z) n += s; } if (n > 6ull << 30) { big = true; break; } }
    DWORD code = 1; GetExitCodeProcess(pi.hProcess, &code); CloseHandle(job); WaitForSingleObject(pi.hProcess, 5000); CloseHandle(pi.hThread); CloseHandle(pi.hProcess); DeleteFileW(near_.c_str()); if (progress.cancel) return L"stopped"; return big ? L"it is far too large inside" : code ? L"the comic archive is damaged or locked with a password" : L"";
}
