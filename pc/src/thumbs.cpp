// Small pictures of photos, films, covers and first pages, made on two threads in the background.
#include "app.h"
#include <winrt/Windows.Foundation.h>
#include <winrt/Windows.Storage.h>
#include <winrt/Windows.Storage.Streams.h>
#include <winrt/Windows.Data.Pdf.h>
#include <shlobj.h>
#include <shcore.h>
#include <shlwapi.h>
#include <wincodec.h>
#include <algorithm>
#include <condition_variable>
#include <deque>
#include <thread>
using winrt::com_ptr; using winrt::check_hresult;
static const int LONG_SIDE = 420;
static std::mutex lock; static std::condition_variable wake; static std::deque<Entry> wishes; static std::deque<std::pair<wstring, Thumb>> made; static std::set<wstring> asked; static bool quit; static int working; static std::condition_variable idle; static HWND who; static UINT what; static vector<std::thread> crew;

wstring thumbKey(const Entry &e) { return e.path + L"|" + std::to_wstring(e.time) + L"|" + std::to_wstring(e.size); }
static Thumb fromSource(IWICImagingFactory *f, IWICBitmapSource *s)
{
    UINT w, h; check_hresult(s->GetSize(&w, &h)); double k = std::min(1.0, (double)LONG_SIDE / std::max(w, h)); Thumb t; t.w = std::max(1, (int)(w * k)); t.h = std::max(1, (int)(h * k));
    com_ptr<IWICBitmapScaler> z; check_hresult(f->CreateBitmapScaler(z.put())); check_hresult(z->Initialize(s, t.w, t.h, WICBitmapInterpolationModeFant));
    com_ptr<IWICFormatConverter> c; check_hresult(f->CreateFormatConverter(c.put())); check_hresult(c->Initialize(z.get(), GUID_WICPixelFormat32bppPBGRA, WICBitmapDitherTypeNone, nullptr, 0, WICBitmapPaletteTypeCustom));
    t.px.resize((size_t)t.w * t.h); check_hresult(c->CopyPixels(nullptr, t.w * 4, (UINT)t.px.size() * 4, (BYTE *)t.px.data())); return t;
}
static Thumb fromStream(IWICImagingFactory *f, IStream *in)
{
    com_ptr<IWICBitmapDecoder> d; check_hresult(f->CreateDecoderFromStream(in, nullptr, WICDecodeMetadataCacheOnDemand, d.put())); com_ptr<IWICBitmapFrameDecode> fr; check_hresult(d->GetFrame(0, fr.put()));
    com_ptr<IWICMetadataQueryReader> m; PROPVARIANT v; PropVariantInit(&v); int turn = 1; if (SUCCEEDED(fr->GetMetadataQueryReader(m.put())) && SUCCEEDED(m->GetMetadataByName(L"/app1/ifd/{ushort=274}", &v)) && v.vt == VT_UI2) turn = v.uiVal; PropVariantClear(&v);
    Thumb t = fromSource(f, fr.get()); if (turn < 2 || turn > 8) return t;
    Thumb o; bool side = turn > 4; o.w = side ? t.h : t.w; o.h = side ? t.w : t.h; o.px.resize(t.px.size());      // the way the camera was held
    for (int y = 0; y < o.h; y++) for (int x = 0; x < o.w; x++) { int a, b; switch (turn) { case 2: a = t.w - 1 - x; b = y; break; case 3: a = t.w - 1 - x; b = t.h - 1 - y; break; case 4: a = x; b = t.h - 1 - y; break; case 5: a = y; b = x; break; case 6: a = y; b = t.h - 1 - x; break; case 7: a = t.w - 1 - y; b = t.h - 1 - x; break; default: a = t.w - 1 - y; b = x; } o.px[(size_t)y * o.w + x] = t.px[(size_t)b * t.w + a]; }
    return o;
}
static Thumb fromPdf(IWICImagingFactory *f, const wstring &path)      // the first page, drawn by Windows
{
    using namespace winrt::Windows; auto file = Storage::StorageFile::GetFileFromPathAsync(path).get(); auto doc = Data::Pdf::PdfDocument::LoadFromFileAsync(file).get(); auto page = doc.GetPage(0);
    Storage::Streams::InMemoryRandomAccessStream mem; Data::Pdf::PdfPageRenderOptions o; auto s = page.Size(); double k = LONG_SIDE / std::max(s.Width, s.Height); o.DestinationWidth(std::max(1u, (uint32_t)(s.Width * k))); o.DestinationHeight(std::max(1u, (uint32_t)(s.Height * k)));
    page.RenderToStreamAsync(mem, o).get(); com_ptr<IStream> in; check_hresult(CreateStreamOverRandomAccessStream(winrt::get_unknown(mem), IID_PPV_ARGS(in.put()))); return fromStream(f, in.get());
}
static Thumb fromShell(IWICImagingFactory *f, const wstring &path)      // films and song covers
{
    com_ptr<IShellItemImageFactory> i; check_hresult(SHCreateItemFromParsingName(path.c_str(), nullptr, IID_PPV_ARGS(i.put()))); HBITMAP b = nullptr; check_hresult(i->GetImage({ LONG_SIDE, LONG_SIDE }, SIIGBF_THUMBNAILONLY | SIIGBF_BIGGERSIZEOK, &b));
    com_ptr<IWICBitmap> w; HRESULT r = f->CreateBitmapFromHBITMAP(b, nullptr, WICBitmapIgnoreAlpha, w.put()); DeleteObject(b); check_hresult(r); return fromSource(f, w.get());
}
static void worker()
{
    winrt::init_apartment(); { com_ptr<IWICImagingFactory> f; CoCreateInstance(CLSID_WICImagingFactory, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(f.put())); SetThreadPriority(GetCurrentThread(), THREAD_PRIORITY_BELOW_NORMAL);
    for (;;) {
        Entry e; { std::unique_lock g(lock); wake.wait(g, [] { return quit || !wishes.empty(); }); if (quit) break; e = std::move(wishes.back()); wishes.pop_back(); working++; }
        Thumb t; try {
            if (e.kind == SHOTS || e.kind == PHOTOS) { com_ptr<IStream> in; check_hresult(SHCreateStreamOnFileEx(e.path.c_str(), STGM_READ | STGM_SHARE_DENY_WRITE, 0, FALSE, nullptr, in.put())); t = fromStream(f.get(), in.get()); }
            else if (e.kind == BOOKKIND) { if (e.ext == L"pdf") t = fromPdf(f.get(), e.path); } else t = fromShell(f.get(), e.path);
        } catch (...) { t = {}; }      // no picture: the icon stays
        { std::lock_guard g(lock); made.emplace_back(thumbKey(e), std::move(t)); working--; } idle.notify_all(); PostMessageW(who, what, 0, 0);
    } } winrt::uninit_apartment();
}
void thumbsStart(HWND h, UINT m) { who = h; what = m; for (int i = 0; i < 2; i++) crew.emplace_back(worker); }
void thumbsStop() { { std::lock_guard g(lock); quit = true; wishes.clear(); } wake.notify_all(); for (auto &t : crew) t.join(); crew.clear(); }
void thumbWant(const Entry &e) { std::lock_guard g(lock); if (!asked.insert(thumbKey(e)).second) return; wishes.push_back(e); if (wishes.size() > 120) { asked.erase(thumbKey(wishes.front())); wishes.pop_front(); } wake.notify_one(); }
bool thumbTake(wstring &k, Thumb &t) { std::lock_guard g(lock); if (made.empty()) return false; k = std::move(made.front().first); t = std::move(made.front().second); made.pop_front(); asked.erase(k); return true; }
void thumbsForget() { std::unique_lock g(lock); for (auto &w : wishes) asked.erase(thumbKey(w)); wishes.clear(); idle.wait_for(g, std::chrono::seconds(3), [] { return working == 0; }); }
