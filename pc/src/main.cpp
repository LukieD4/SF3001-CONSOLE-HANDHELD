// SF3001 for Windows: the console's menu, for a mouse and a keyboard. Our own code and artwork.
//   SF3001_PC_APPLICATION.EXE                 uses the card it sits on, or the first SF3001 card it finds
//   SF3001_PC_APPLICATION.EXE --card FOLDER   uses that folder instead (for trying things out)
#include "app.h"
#include "version.h"
#include "icons.h"
#include "vs.h"
#include "ps.h"
#include <windowsx.h>
#include <d2d1_1.h>
#include <d3d11_1.h>
#include <dwrite_3.h>
#include <dxgi1_3.h>
#include <shellapi.h>
#include <shlobj.h>
#include <shlwapi.h>
#include <wincodec.h>
#include <wrl/client.h>
#include <xaudio2.h>
#include <algorithm>
#include <cmath>
#include <filesystem>
#include <thread>
using Microsoft::WRL::ComPtr;
#define TRY(x) do { HRESULT r_ = (x); if (FAILED(r_)) return r_; } while (0)
enum { MSG_THUMB = WM_APP + 1, MSG_SCAN, MSG_PLAN, MSG_POOL, MSG_CLOCK, MSG_NEWS, MSG_NEWAPP, MSG_CLEAN, MSG_SLIM, MSG_TUBE };

static HWND win; static bool testing; static wstring wantedCard; static double now, dt;
static double clockNow() { static LARGE_INTEGER f, z; LARGE_INTEGER t; if (!f.QuadPart) { QueryPerformanceFrequency(&f); QueryPerformanceCounter(&z); } QueryPerformanceCounter(&t); return (double)(t.QuadPart - z.QuadPart) / f.QuadPart; }
static float ease(float t) { t = std::clamp(t, 0.f, 1.f); return t * t * (3 - 2 * t); }
static vector<BYTE> resource(const wchar_t *n) { HRSRC r = FindResourceW(nullptr, n, RT_RCDATA); auto p = (const BYTE *)LockResource(LoadResource(nullptr, r)); return { p, p + SizeofResource(nullptr, r) }; }

// ---- colours, from the console's list
struct Theme { const wchar_t *name; BYTE c[4][3]; };
static const Theme themes[] = {
    { L"Ocean",  { { 2, 10, 28 }, { 8, 62, 128 },  { 70, 170, 220 },  { 225, 250, 255 } } }, { L"Dusk",   { { 14, 6, 32 }, { 84, 38, 132 }, { 200, 112, 200 }, { 255, 232, 250 } } },
    { L"Forest", { { 2, 18, 16 }, { 10, 88, 66 },  { 104, 196, 130 }, { 236, 255, 226 } } }, { L"Ember",  { { 28, 6, 6 },  { 140, 40, 20 }, { 240, 148, 60 },  { 255, 246, 214 } } },
    { L"Rose",   { { 28, 6, 18 }, { 144, 34, 78 }, { 240, 130, 160 }, { 255, 236, 240 } } }, { L"Slate",  { { 10, 13, 18 }, { 58, 70, 86 }, { 150, 166, 184 }, { 246, 250, 255 } } } };
static float ramp[4][4]; static const Theme *theme = &themes[0];

// ---- sound: the console's own clips, mixed so that quick ones never cut each other off
enum Snd { S_MOVE, S_SLIDE, S_OPEN, S_BACK, SOUNDS };
static struct { ComPtr<IXAudio2> x; IXAudio2MasteringVoice *out = nullptr; IXAudio2SourceVoice *v[8] = {}; vector<BYTE> clip[SOUNDS]; int next = 0; bool on = true; } snd;
static void soundOpen()
{
    static const wchar_t *n[] = { L"move", L"slide", L"open", L"back" }; for (int i = 0; i < SOUNDS; i++) snd.clip[i] = resource(n[i]);
    WAVEFORMATEX f = { WAVE_FORMAT_PCM, 1, 48000, 96000, 2, 16, 0 }; if (testing || FAILED(XAudio2Create(&snd.x)) || FAILED(snd.x->CreateMasteringVoice(&snd.out))) { snd.x = nullptr; return; }
    for (auto &v : snd.v) if (FAILED(snd.x->CreateSourceVoice(&v, &f))) v = nullptr;
}
static void play(Snd s)
{
    if (!snd.x || !snd.on) return; auto v = snd.v[snd.next++ % 8]; if (!v || snd.clip[s].size() < 44) return; XAUDIO2_VOICE_STATE st; v->GetState(&st, XAUDIO2_VOICE_NOSAMPLESPLAYED); if (st.BuffersQueued > 1) return;
    XAUDIO2_BUFFER b = {}; b.Flags = XAUDIO2_END_OF_STREAM; b.pAudioData = snd.clip[s].data() + 44; b.AudioBytes = (UINT32)snd.clip[s].size() - 44; v->SubmitSourceBuffer(&b); v->Start();
}

// ---- drawing
static ComPtr<ID3D11Device> dev; static ComPtr<ID3D11DeviceContext> gpu; static ComPtr<IDXGISwapChain1> chain; static ComPtr<ID3D11RenderTargetView> view; static ComPtr<ID3D11VertexShader> vs; static ComPtr<ID3D11PixelShader> ps; static ComPtr<ID3D11Buffer> cb;
static ComPtr<ID2D1Factory1> d2; static ComPtr<ID2D1DeviceContext> dc; static ComPtr<ID2D1Bitmap1> target, icons; static ComPtr<ID2D1SolidColorBrush> brush;
static ComPtr<IDWriteFactory5> dw; static ComPtr<IDWriteTextFormat> font[3]; static ComPtr<IDWriteInMemoryFontFileLoader> fontMem; static ComPtr<IWICImagingFactory> wic;
enum { SMALL, MID, BIG }; static const float px[3] = { 13, 16, 22 };
struct Pic { ComPtr<ID2D1Bitmap1> b; float w = 0, h = 0, in = 0; double used = 0; }; static std::map<wstring, Pic> pics;
static float S = 1, VW = 1100, VH = 700;      // size of one drawing unit, and of the window in those units

static HRESULT fontsOpen()
{
    TRY(DWriteCreateFactory(DWRITE_FACTORY_TYPE_SHARED, __uuidof(IDWriteFactory5), (IUnknown **)dw.GetAddressOf())); static vector<BYTE> ttf = resource(L"font");
    ComPtr<IDWriteFontFile> file; ComPtr<IDWriteFontSetBuilder1> set; ComPtr<IDWriteFontSet> fs; ComPtr<IDWriteFontCollection1> own; const wchar_t *name = L"Bitstream Vera Sans";
    if (FAILED(dw->CreateInMemoryFontFileLoader(&fontMem)) || FAILED(dw->RegisterFontFileLoader(fontMem.Get())) || FAILED(fontMem->CreateInMemoryFontFileReference(dw.Get(), ttf.data(), (UINT32)ttf.size(), nullptr, &file)) || FAILED(dw->CreateFontSetBuilder(&set)) || FAILED(set->AddFontFile(file.Get())) || FAILED(set->CreateFontSet(&fs)) || FAILED(dw->CreateFontCollectionFromFontSet(fs.Get(), &own))) { own = nullptr; name = L"Verdana"; }
    for (int i = 0; i < 3; i++) { TRY(dw->CreateTextFormat(name, own.Get(), DWRITE_FONT_WEIGHT_NORMAL, DWRITE_FONT_STYLE_NORMAL, DWRITE_FONT_STRETCH_NORMAL, px[i], L"", &font[i])); font[i]->SetWordWrapping(DWRITE_WORD_WRAPPING_NO_WRAP); DWRITE_TRIMMING t = { DWRITE_TRIMMING_GRANULARITY_CHARACTER }; ComPtr<IDWriteInlineObject> dots; dw->CreateEllipsisTrimmingSign(font[i].Get(), &dots); font[i]->SetTrimming(&t, dots.Get()); }
    return S_OK;
}
static HRESULT targetOpen()
{
    ComPtr<ID3D11Texture2D> t; ComPtr<IDXGISurface> s; TRY(chain->GetBuffer(0, IID_PPV_ARGS(&t))); TRY(dev->CreateRenderTargetView(t.Get(), nullptr, &view)); TRY(t.As(&s));
    auto p = D2D1::BitmapProperties1(D2D1_BITMAP_OPTIONS_TARGET | D2D1_BITMAP_OPTIONS_CANNOT_DRAW, D2D1::PixelFormat(DXGI_FORMAT_B8G8R8A8_UNORM, D2D1_ALPHA_MODE_IGNORE)); TRY(dc->CreateBitmapFromDxgiSurface(s.Get(), &p, &target)); dc->SetTarget(target.Get()); return S_OK;
}
static HRESULT screenOpen()
{
    pics.clear(); icons = nullptr; brush = nullptr; target = nullptr; dc = nullptr; view = nullptr; chain = nullptr;
    D3D_FEATURE_LEVEL lv[] = { D3D_FEATURE_LEVEL_11_0, D3D_FEATURE_LEVEL_10_1, D3D_FEATURE_LEVEL_10_0 }; HRESULT h = E_FAIL;
    for (auto type : { D3D_DRIVER_TYPE_HARDWARE, D3D_DRIVER_TYPE_WARP }) if (SUCCEEDED(h = D3D11CreateDevice(nullptr, type, nullptr, D3D11_CREATE_DEVICE_BGRA_SUPPORT, lv, 3, D3D11_SDK_VERSION, dev.ReleaseAndGetAddressOf(), nullptr, gpu.ReleaseAndGetAddressOf()))) break;
    TRY(h); ComPtr<IDXGIDevice1> gd; ComPtr<IDXGIAdapter> ad; ComPtr<IDXGIFactory2> gf; ComPtr<ID2D1Device> dd; TRY(dev.As(&gd)); TRY(gd->GetAdapter(&ad)); TRY(ad->GetParent(IID_PPV_ARGS(&gf))); gd->SetMaximumFrameLatency(1);
    DXGI_SWAP_CHAIN_DESC1 c = {}; c.Format = DXGI_FORMAT_B8G8R8A8_UNORM; c.SampleDesc.Count = 1; c.BufferUsage = DXGI_USAGE_RENDER_TARGET_OUTPUT; c.BufferCount = 2; c.SwapEffect = DXGI_SWAP_EFFECT_FLIP_DISCARD; c.Scaling = DXGI_SCALING_NONE;
    TRY(gf->CreateSwapChainForHwnd(dev.Get(), win, &c, nullptr, nullptr, &chain)); gf->MakeWindowAssociation(win, DXGI_MWA_NO_ALT_ENTER);
    TRY(d2->CreateDevice(gd.Get(), &dd)); TRY(dd->CreateDeviceContext(D2D1_DEVICE_CONTEXT_OPTIONS_NONE, &dc)); dc->SetTextAntialiasMode(D2D1_TEXT_ANTIALIAS_MODE_GRAYSCALE); TRY(dc->CreateSolidColorBrush(D2D1::ColorF(1, 1, 1), &brush)); TRY(targetOpen());
    TRY(dev->CreateVertexShader(backVs, sizeof backVs, nullptr, vs.ReleaseAndGetAddressOf())); TRY(dev->CreatePixelShader(backPs, sizeof backPs, nullptr, ps.ReleaseAndGetAddressOf())); D3D11_BUFFER_DESC b = { 96, D3D11_USAGE_DEFAULT, D3D11_BIND_CONSTANT_BUFFER }; TRY(dev->CreateBuffer(&b, nullptr, cb.ReleaseAndGetAddressOf()));
    static vector<BYTE> png = resource(L"icons"); ComPtr<IWICStream> st; ComPtr<IWICBitmapDecoder> de; ComPtr<IWICBitmapFrameDecode> fr; ComPtr<IWICFormatConverter> co; TRY(wic->CreateStream(&st)); TRY(st->InitializeFromMemory(png.data(), (DWORD)png.size())); TRY(wic->CreateDecoderFromStream(st.Get(), nullptr, WICDecodeMetadataCacheOnLoad, &de)); TRY(de->GetFrame(0, &fr));
    TRY(wic->CreateFormatConverter(&co)); TRY(co->Initialize(fr.Get(), GUID_WICPixelFormat32bppPBGRA, WICBitmapDitherTypeNone, nullptr, 0, WICBitmapPaletteTypeCustom)); return dc->CreateBitmapFromWicBitmap(co.Get(), nullptr, &icons);
}
static D2D1_RECT_F box(float x, float y, float w, float h) { return { x, y, x + w, y + h }; }
static void ink(float v, float a) { brush->SetColor(D2D1::ColorF(v, v, v, std::clamp(a, 0.f, 1.f))); }
static void ink3(int r, int g, int b, float a) { brush->SetColor(D2D1::ColorF(r / 255.f, g / 255.f, b / 255.f, std::clamp(a, 0.f, 1.f))); }
static void fill(float x, float y, float w, float h, float r) { dc->FillRoundedRectangle({ box(x, y, w, h), r, r }, brush.Get()); }
static void frame(float x, float y, float w, float h, float r, float t) { dc->DrawRoundedRectangle({ box(x, y, w, h), r, r }, brush.Get(), t); }
static void icon(int i, float x, float y, float s, float a, float shade = .45f)
{
    if (!icons || a <= .003f) return; auto src = box(i * 192.f, 0, 192, 192); auto old = dc->GetAntialiasMode(); dc->SetAntialiasMode(D2D1_ANTIALIAS_MODE_ALIASED);
    if (shade > 0) { ink(0, a * shade); auto d = box(x + s * .02f, y + s * .035f, s, s); dc->FillOpacityMask(icons.Get(), brush.Get(), &d, &src); }
    dc->SetAntialiasMode(old); auto d = box(x, y, s, s); dc->DrawBitmap(icons.Get(), &d, a, D2D1_INTERPOLATION_MODE_HIGH_QUALITY_CUBIC, &src);
}
static ComPtr<IDWriteTextLayout> layout(int f, const wstring &s, float w) { ComPtr<IDWriteTextLayout> l; dw->CreateTextLayout(s.c_str(), (UINT32)s.size(), font[f].Get(), std::max(w, 1.f), 60, &l); return l; }
static float width(int f, const wstring &s) { auto l = layout(f, s, 4000); DWRITE_TEXT_METRICS m = {}; if (l) l->GetMetrics(&m); return m.widthIncludingTrailingWhitespace; }
enum { LEFT, CENTRE, RIGHT };
static float text(int f, const wstring &s, float x, float y, float a, float w = 4000, int side = LEFT, float shade = .55f)      // returns the width it took
{
    if (s.empty() || a <= .003f) return 0; auto l = layout(f, s, w); if (!l) return 0; DWRITE_TEXT_METRICS m; l->GetMetrics(&m); float t = std::min(m.widthIncludingTrailingWhitespace, w); if (side == CENTRE) x -= t / 2; if (side == RIGHT) x -= t;
    x = roundf(x * S) / S; y = roundf(y * S) / S; if (shade > 0) { ink(0, a * shade); dc->DrawTextLayout({ x + 1, y + 1.2f }, l.Get(), brush.Get(), D2D1_DRAW_TEXT_OPTIONS_NO_SNAP); } ink(1, a); dc->DrawTextLayout({ x, y }, l.Get(), brush.Get(), D2D1_DRAW_TEXT_OPTIONS_ENABLE_COLOR_FONT); return t;
}
static void halo(float x, float y, float r, float a)      // the soft light behind the chosen icon
{
    static ComPtr<ID2D1RadialGradientBrush> g; static ID2D1DeviceContext *of; if (of != dc.Get()) { of = dc.Get(); D2D1_GRADIENT_STOP s[] = { { 0, D2D1::ColorF(1, 1, 1, .34f) }, { .45f, D2D1::ColorF(1, 1, 1, .12f) }, { 1, D2D1::ColorF(1, 1, 1, 0) } }; ComPtr<ID2D1GradientStopCollection> c; dc->CreateGradientStopCollection(s, 3, &c); dc->CreateRadialGradientBrush(D2D1::RadialGradientBrushProperties({ 0, 0 }, { 0, 0 }, 1, 1), c.Get(), g.ReleaseAndGetAddressOf()); }
    if (!g) return; g->SetCenter({ x, y }); g->SetRadiusX(r); g->SetRadiusY(r); g->SetOpacity(a); dc->FillEllipse({ { x, y }, r, r }, g.Get());
}
static void picture(Pic &p, float x, float y, float w, float h, float r, float a, bool cover)
{
    float k = cover ? std::max(w / p.w, h / p.h) : std::min(w / p.w, h / p.h), sw = w / k, sh = h / k; auto src = cover ? box((p.w - sw) / 2, (p.h - sh) / 2, sw, sh) : box(0, 0, p.w, p.h); auto dst = cover ? box(x, y, w, h) : box(x + (w - p.w * k) / 2, y + (h - p.h * k) / 2, p.w * k, p.h * k);
    ComPtr<ID2D1RoundedRectangleGeometry> g; d2->CreateRoundedRectangleGeometry({ box(x, y, w, h), r, r }, &g); dc->PushLayer(D2D1::LayerParameters(box(x, y, w, h), g.Get()), nullptr); if (!cover) { ink3(10, 11, 16, .8f * a); dc->FillRectangle(box(x, y, w, h), brush.Get()); }
    dc->DrawBitmap(p.b.Get(), &dst, a, D2D1_INTERPOLATION_MODE_HIGH_QUALITY_CUBIC, &src); dc->PopLayer();
}

// ---- what is going on
static CardInfo card; static vector<Entry> all; static vector<int> shown; static Section at = ALBUM; static int console = -1 /* only its games */; static wstring inGame /* its saves are shown */; static float gamesAt; static int only = -1;      // only: one kind inside the album
static float glide; static struct { float to = 0, now = 0; } scroll[SECTIONS]; static float contentH, viewH; static std::set<wstring> chosen; static int focus = -1, anchor = -1; static bool keyed;      // keyed: moved with the keyboard, so keep the focus in sight
static wstring find; static bool finding; static double started, changed; static bool ejected; static wstring ejectNote; static bool scanning;
static struct { wstring say; double until = 0; bool bad = false; } toast;
struct MenuItem { wstring name; int act; bool on = false; }; static struct { bool on = false; float x, y; vector<MenuItem> it; } menu;
enum Ask { A_NONE, A_DELETE, A_RENAME, A_SIZE, A_COMIC, A_POOL, A_PIN, A_UPDATE, A_AGE, A_CLEAN, A_CONSOLE, A_COVER, A_SLIM, A_TUBE }; static struct { Ask what = A_NONE; wstring title, note, text, wrong; bool all = false, fit = true; Plan plan; vector<wstring> paths; } ask;
static bool asksText() { return ask.what == A_RENAME || ask.what == A_COMIC || ask.what == A_POOL || ask.what == A_TUBE || ask.what == A_PIN; }
static bool planning; static double planFrom; static struct { int step = 0, turn = 0; PoolFacts f; std::shared_ptr<std::atomic<bool>> cancel; } pool;      // step: 0 waiting for a link, 1 looking, 2 found
static struct { int step = 0, turn = 0; TubeFacts f; std::shared_ptr<TubeLook> look; bool song = true; } tube;      // the same for YouTube
static bool dropping; static int dropCount; static wstring dropLink; static struct { float x = -1, y = -1; bool down = false, dragged = false; float dx, dy; int on = -1; float bar = -1; } mouse;
enum Act { NOTHING, GO, ONLY, UPLOAD, ITEM, SEARCH, SEARCH_CLEAR, STOP, CLOSE_TOAST, M_ITEM, M_OUT, D_YES, D_NO, D_FIELD, BAR, EJECT, BACKUP, OPEN, SAVE, RENAME, REMOVE, REVEAL, SELECT_ALL, AGAIN, SOURCE, D_ALT, D_SMALL, TO_COMIC, PASSCODE, UPDATE, MARK /* and the next two */, MARK_TEEN, MARK_ADULT, CLEAN, LEAVE, CONSOLE, COVER, UNCOVER, SMALLER, PICK /* and one for each console */ };
struct Zone { float x, y, w, h; int act, n; wstring name; }; static vector<Zone> zones, live; static int hot = -1;
static const wchar_t *const sectionName[] = { L"Album", L"Music", L"Movies", L"Books", L"Games", L"BIOS", L"Card" }; static const int sectionIcon[] = { I_PHOTO, I_NOTE, I_FILM, I_BOOK, I_PAD, I_CHIP, I_CARD }; static const int kindIcon[] = { I_CAMERA, I_PHOTO, I_FILM, I_NOTE, I_FILM, I_BOOK, I_PAD, I_CARD, I_CHIP };

static void tell(const wstring &s, bool bad = false) { toast = { s, now + (bad ? 9 : 6), bad }; }
static wstring plural(size_t n, const wchar_t *one) { return std::to_wstring(n) + L" " + one + (n == 1 ? L"" : L"s"); }
static void zone(float x, float y, float w, float h, int act, int n = 0, const wstring &name = L"") { zones.push_back({ x, y, w, h, act, n, name }); }
static bool isHot(int act, int n = 0) { return hot >= 0 && hot < (int)live.size() && live[hot].act == act && live[hot].n == n; }
static bool lines() { return at == MUSIC || at == GAMES || at == BIOSES; }      // a list instead of pictures
static bool missing(const Entry &e) { return e.path[0] == L'?'; }      // a BIOS the card does not have
static const Entry *theGame() { if (!inGame.empty()) for (auto &e : all) if (e.kind == GAME && e.path == inGame) return &e; return nullptr; }
static void filter()
{
    if (!inGame.empty() && !theGame()) inGame.clear();
    shown.clear(); wstring f = find; CharLowerBuffW(f.data(), (DWORD)f.size());
    for (int i = 0; i < (int)all.size(); i++) { auto &e = all[i]; if (kindInfo[e.kind].section != at || (at == ALBUM && only >= 0 && e.kind != only)) continue; if (at == GAMES && (inGame.empty() ? e.kind != GAME || (console >= 0 && e.sys != console) : e.kind != SAVED || e.game != inGame)) continue; if (!f.empty()) { wstring n = e.name + L" " + e.folder; CharLowerBuffW(n.data(), (DWORD)n.size()); if (n.find(f) == wstring::npos) continue; } shown.push_back(i); }
    std::set<wstring> keep; for (int i : shown) if (chosen.count(all[i].path)) keep.insert(all[i].path); chosen.swap(keep); if (focus >= (int)shown.size()) focus = (int)shown.size() - 1; anchor = std::min(anchor, focus);
}
static void look()      // read the card again, in the background
{
    if (card.root.empty() || scanning) return; scanning = true; struct Job { wstring root; }; auto j = new Job{ card.root };
    CloseHandle(CreateThread(nullptr, 0, [](void *p) -> DWORD { auto j = (Job *)p; auto l = new vector<Entry>(scanCard(j->root)); if (!PostMessageW(win, MSG_SCAN, 0, (LPARAM)l)) delete l; delete j; return 0; }, j, 0, nullptr));
}
static bool messy, tidy;      // messy: the card seems to have something nothing uses. tidy: looked, and it is not so
static void applyCard(const CardInfo &c)
{
    messy = !tidy && clutterMaybe(c.root); card = c; snd.on = c.sound; theme = &themes[0]; for (auto &t : themes) if (c.theme == t.name) theme = &t;
}
// the console's clock: at once when the card is found, then every 30 seconds, by a timer that also runs while a file window is open
static DWORD serial; static std::atomic<bool> clockBusy; static wstring clockSaid; static bool clockOk;
static void newsCard();
static void clockTick()
{
    if (card.root.empty() || clockBusy.exchange(true)) return; std::thread([r = card.root, n = serial] { auto w = new wstring(setConsoleClock(r, n)); clockBusy = false; if (!PostMessageW(win, MSG_CLOCK, 0, (LPARAM)w)) delete w; }).detach();
}
static void findNow()
{
    if (!card.root.empty()) { if (cardThere(card.root) && cardSerial(card.root) == serial) { if (!progress.busy) applyCard(readCard(card.root)); return; } card = {}; all.clear(); shown.clear(); chosen.clear(); ask.what = A_NONE; menu.on = false; if (progress.busy) progress.cancel = true; return; }
    wstring r = findCard(wantedCard); if (r.empty()) return; if (ejected && !ejectNote.empty()) return; ejected = false; serial = cardSerial(r); clockSaid.clear(); tidy = false; applyCard(readCard(r)); started = now; look(); clockTick(); newsCard();
}
static void go(int s) { s = std::clamp(s, 0, SECTIONS - 1); if (s == at) return; at = (Section)s; inGame.clear(); play(S_SLIDE); chosen.clear(); focus = anchor = -1; changed = now; find.clear(); finding = false; menu.on = false; filter(); }

static void enterGame(const wstring &path) { inGame = path; gamesAt = scroll[GAMES].to; scroll[GAMES] = {}; find.clear(); finding = false; chosen.clear(); focus = anchor = -1; changed = now; filter(); play(S_OPEN); }
static void leaveGame() { wstring was = inGame; inGame.clear(); scroll[GAMES] = { gamesAt, gamesAt }; find.clear(); finding = false; chosen.clear(); changed = now; filter(); focus = -1; for (int i = 0; i < (int)shown.size(); i++) if (all[shown[i]].path == was) focus = anchor = i, chosen.insert(was); play(S_BACK); }

// ---- doing things
static void send(Plan p, const wstring &say)      // with a passcode on the card: who is it for? A pool has its own rating
{
    p.root = card.root; if (!card.lock || !card.flags || p.items.empty() || p.items[0].pool || std::all_of(p.items.begin(), p.items.end(), [](auto &i) { return i.game; })) { startJob(std::move(p), say); return; }
    ask = { A_AGE, p.items.size() == 1 ? L"Who may open this?" : L"Who may open these?", p.items.size() == 1 ? p.items[0].name : plural(p.items.size(), L"file"), say, L"" }; ask.plan = std::move(p);
}
static void sendFor(int level) { ask.what = A_NONE; ask.plan.level = level ? level : -1; wstring say; say.swap(ask.text); play(S_OPEN); startJob(std::move(ask.plan), say); }      // for everyone: no mark, so what a file says by itself still counts
static void begin(Plan p, bool asked = false)      // everything is settled: off it goes
{
    if (p.songs && card.covers && !asked) {      // the last question before the copying
        bool one = p.songs == 1; ask = { A_COVER, one ? L"Upload this song?" : L"Upload these " + std::to_wstring(p.songs) + L" songs?", one ? wstring(PathFindFileNameW(std::find_if(p.items.begin(), p.items.end(), [](auto &i) { return kindOf(i.from) == SONGS; })->from.c_str())) : L"", L"",
            p.bare < 0 ? L"" : p.bare == 0 ? (one ? L"It has a picture. A new one is shown instead." : L"They have pictures. A new one is shown instead.") : one ? L"It has no picture yet." : p.bare == p.songs ? L"They have no picture yet." : std::to_wstring(p.bare) + L" of them " + (p.bare == 1 ? L"has" : L"have") + L" no picture. A new one goes to " + (p.bare == 1 ? L"that one." : L"those.") }; ask.plan = std::move(p); play(S_OPEN); return; }
    wstring why; unsigned long long need = 0; for (auto &i : p.items) need += i.guess; if (!freeEnough(card.root, need, why)) { play(S_BACK); return tell(why, true); }
    int best = -1, kinds = 0; for (int k = 0; k < ALLKINDS; k++) if (p.count[k]) { kinds++; if (best < 0 || p.count[k] > p.count[best]) best = k; }
    wstring say = L"%d file%s uploaded."; if (kinds > 1) { say = L"%d file%s uploaded:"; bool first = true; for (int k = 0; k < ALLKINDS; k++) if (p.count[k]) { say += (first ? L" " : L", ") + std::to_wstring(p.count[k]) + L" to " + kindInfo[k].name; first = false; } say += L"."; }
    if (p.count[GAME] && std::all_of(p.items.begin(), p.items.end(), [](auto &i) { return !i.dir.empty() && !i.dir.starts_with(card.root + L"PS") && i.game; }) && std::none_of(p.items.begin(), p.items.end(), [](auto &i) { return card.mine.count(i.dir.substr(card.root.size())); })) say += p.items.size() == 1 ? L" It opens in the Original menu." : L" They open in the Original menu.";
    if (best == GAME) { if (at == GAMES && !inGame.empty()) leaveGame(); console = -1; if (at == GAMES) filter(); }
    if (best >= 0) { Section s = kindInfo[best].section; if (s != at) go(s); if (s == ALBUM && only >= 0 && only != best) { only = -1; filter(); } } play(S_OPEN); send(std::move(p), say);
}
static void planned(Plan &p)      // looked through: is there something to ask first?
{
    if (card.root.empty() || progress.cancel) return;
    if (!p.comic.empty()) { wstring first = PathFindFileNameW(p.comic.front().c_str()), last = PathFindFileNameW(p.comic.back().c_str()); ask.what = A_COMIC; ask.title = L"Make a comic from these " + std::to_wstring(p.comic.size()) + L" pictures?"; ask.note = first + L" to " + last; ask.text = p.comicName; ask.wrong.clear(); ask.all = true; ask.fit = true; ask.plan = std::move(p); play(S_OPEN); return; }
    if (!p.unsure.empty()) { size_t n = p.unsure.size(); ask.what = A_CONSOLE; ask.title = n == 1 ? L"Which console is this for?" : L"Which console are these for?"; ask.note = PathFindFileNameW(p.unsure[0].c_str()) + (n > 1 ? L" and " + std::to_wstring(n - 1) + L" more" : wstring()); play(S_OPEN); return; }
    if (p.items.empty() && !p.whySkipped.empty()) { play(S_BACK); return tell(p.firstSkipped + L" " + p.whySkipped + L"." + (p.skipped > 1 ? L" " + std::to_wstring(p.skipped - 1) + L" more skipped." : L""), true); }
    if (p.items.empty()) { play(S_BACK); return tell(p.skipped ? L"The console cannot open " + (p.skipped == 1 ? p.firstSkipped : L"these " + plural(p.skipped, L"file")) + L"." : p.same ? L"Already on the card." : L"There was nothing in there to upload.", p.skipped > 0); }
    if (p.bigFilms + p.bigPictures + p.bigComics + p.bigSongs + p.bigBooks && p.less < p.full) {
        wstring n; auto add = [&](int c, const wchar_t *w) { if (c) n += (n.empty() ? L"" : L", ") + plural(c, w); }; add(p.bigFilms, L"film"); add(p.bigPictures, L"photo"); add(p.bigComics, L"comic"); add(p.bigSongs, L"song"); add(p.bigBooks, L"book"); int c = p.bigFilms + p.bigPictures + p.bigComics + p.bigSongs + p.bigBooks;
        ask.what = A_SIZE; ask.title = c == 1 ? L"Make it smaller for the console?" : L"Make them smaller for the console?"; ask.note = n; ask.wrong = L"Smaller: about " + sizeText(p.less) + L"      As now: " + sizeText(p.full); ask.plan = std::move(p); play(S_OPEN); return; }
    choose(p, true); begin(std::move(p));
}
static void upload(const vector<wstring> &paths, bool photos = false, int hint = -1)
{
    if (card.root.empty() || planning) return; if (progress.busy) return tell(L"Still busy. Add more when this is done.", true);
    planning = true; planFrom = now; progress.cancel = false; ask.paths = paths; std::thread([paths, root = card.root, in = photos ? ALBUM : at, hint] { CoInitializeEx(nullptr, COINIT_MULTITHREADED); auto p = new Plan(planUpload(root, paths, in, hint)); CoUninitialize(); if (!PostMessageW(win, MSG_PLAN, 0, (LPARAM)p)) delete p; }).detach();
}
static wstring safeName(wstring s, const wchar_t *none = L"Comic") { wstring o; for (wchar_t c : s) if (c >= 32 && !wcschr(L"<>\"?*", c)) o += wcschr(L":/\\|", c) ? L'-' : c; if (o.size() > 100) o.resize(100); while (!o.empty() && (o.back() == L' ' || o.back() == L'.')) o.pop_back(); size_t n = o.find_first_not_of(L" ."); return n == wstring::npos ? none : o.substr(n); }
static void makeBook(const wstring &name, Item i, unsigned long long size)
{
    wstring why; i.name = safeName(name) + L".pdf"; i.dir = folderFor(card.root, BOOKKIND); i.size = size; i.make = COMIC; i.must = true; i.fit = ask.fit; i.guess = ask.fit ? size / 2 : size; if (!freeEnough(card.root, i.guess, why)) { play(S_BACK); return tell(why, true); }
    Plan p; p.level = i.pool ? -1 : ask.plan.level; p.items.push_back(std::move(i)); if (at != BOOKS) go(BOOKS); play(S_OPEN); send(std::move(p), L"%d comic%s made.");
}
static void comicOfChosen()
{
    Plan p; for (int i : shown) if (chosen.count(all[i].path) && (all[i].kind == PHOTOS || all[i].kind == SHOTS)) { p.comic.push_back(all[i].path); if (all[i].level > 0) p.level = std::max(p.level, all[i].level); } if (p.comic.size() < 2) return; if (progress.busy) return tell(L"Still busy. Try again when this is done.", true);
    std::sort(p.comic.begin(), p.comic.end(), [](auto &a, auto &b) { return StrCmpLogicalW(PathFindFileNameW(a.c_str()), PathFindFileNameW(b.c_str())) < 0; }); p.comicName = PathFindFileNameW(p.comic[0].c_str()); if (size_t d = p.comicName.rfind(L'.'); d != wstring::npos) p.comicName.resize(d); progress.cancel = false; ask.paths.clear(); planned(p);
}
// ---- the YouTube source, in Music and Movies
static void tubeStop() { if (tube.look) tube.look->cancel = true; tube.look = nullptr; tube.turn++; tube.step = 0; tube.f = {}; }
// ---- the e621 source
static void poolStop() { if (pool.cancel) *pool.cancel = true; pool.cancel = nullptr; pool.turn++; pool.step = 0; pool.f = {}; }
static void lookStop() { if (ask.what == A_POOL) poolStop(); else if (ask.what == A_TUBE) tubeStop(); }
static bool poolLink(const wstring &t, wstring &host, int &n) { if (poolAddress(t, host, n)) return true; wstring s; for (wchar_t c : t) if (c != L' ') s += c; if (s.empty() || s.size() > 8 || s.find_first_not_of(L"0123456789") != wstring::npos) return false; host = L"e621.net"; n = _wtoi(s.c_str()); return n > 0; }      // a bare number will do
static void poolLook()
{
    wstring host; int n; if (!poolLink(ask.text, host, n)) { ask.wrong = ask.text.empty() ? L"Paste the link of a pool first." : L"That is not an e621 pool link."; play(S_BACK); return; }
    poolStop(); ask.wrong.clear(); ask.all = false; pool.step = 1; pool.cancel = std::make_shared<std::atomic<bool>>(false); play(S_MOVE); std::thread([host, n, turn = pool.turn, c = pool.cancel] { CoInitializeEx(nullptr, COINIT_MULTITHREADED); auto f = new PoolFacts(lookUpPool(host, n, *c)); CoUninitialize(); if (!PostMessageW(win, MSG_POOL, turn, (LPARAM)f)) delete f; }).detach();
}
static wstring clipText() { wstring s; if (!testing && OpenClipboard(win)) { if (auto h = GetClipboardData(CF_UNICODETEXT)) if (auto p = (const wchar_t *)GlobalLock(h)) { s = wstring(p, wcsnlen(p, 3000)); GlobalUnlock(h); } CloseClipboard(); } return s; }
static void tubeLook()
{
    wstring link; if (!tubeAddress(ask.text, link)) { ask.wrong = ask.text.empty() ? L"Paste the link of a video first." : ask.text.find(L"list=") != wstring::npos ? L"That is a whole playlist. Paste the link of one video." : L"That is not the link of a YouTube video."; play(S_BACK); return; }
    tubeStop(); ask.wrong.clear(); ask.all = false; tube.step = 1; tube.look = std::make_shared<TubeLook>(); play(S_MOVE); std::thread([link, turn = tube.turn, l = tube.look] { CoInitializeEx(nullptr, COINIT_MULTITHREADED); auto f = new TubeFacts(lookUpTube(link, *l)); CoUninitialize(); if (!PostMessageW(win, MSG_TUBE, turn, (LPARAM)f)) delete f; }).detach();
}
static void tubeCome(int turn, TubeFacts *f)
{
    if (turn == tube.turn && ask.what == A_TUBE) { tube.look = nullptr; if (f->error.empty()) { tube.f = *f; tube.step = 2; pics.erase(L"tube"); if (Raster r; !f->cover.empty() && decodePicture(f->cover, r, 0, 0)) { vector<unsigned> px(r.w * r.h); for (size_t i = 0; i < px.size(); i++) px[i] = 0xff000000u | r.bgr[i * 3 + 2] << 16 | r.bgr[i * 3 + 1] << 8 | r.bgr[i * 3]; Pic p; p.used = now; p.w = (float)r.w; p.h = (float)r.h; auto bp = D2D1::BitmapProperties1(D2D1_BITMAP_OPTIONS_NONE, D2D1::PixelFormat(DXGI_FORMAT_B8G8R8A8_UNORM, D2D1_ALPHA_MODE_PREMULTIPLIED)); if (dc && SUCCEEDED(dc->CreateBitmap(D2D1::SizeU(r.w, r.h), px.data(), r.w * 4, &bp, &p.b))) pics[L"tube"] = p; } play(S_OPEN); }
        else { tube.step = 0; ask.wrong = f->error; ask.wrong[0] = towupper(ask.wrong[0]); if (ask.wrong.back() != L'.') ask.wrong += L"."; play(S_BACK); } } delete f;
}
static wstring tubeName(bool song) { auto &f = tube.f; return safeName(!song ? f.full : f.artist.empty() ? f.title : f.artist + L" - " + f.title, L"YouTube"); }
static bool tubeSong() { return tube.f.song && (tube.song || !tube.f.film); }      // what the first button gets
static void tubeGo(bool song)
{
    auto &f = tube.f; wstring why; Item i; i.tube = f.tube; i.make = song ? SONG : FILM; i.must = true; i.name = tubeName(song) + (song ? L".mp3" : L".mp4"); i.dir = folderFor(card.root, song ? SONGS : FILMS); i.guess = song ? f.song : f.film; i.size = std::max(1ull, i.guess); if (!freeEnough(card.root, i.guess, why)) { play(S_BACK); return tell(why, true); }
    Plan p; if (song && card.covers && !f.cover.empty()) { i.art = true; p.cover = f.cover; } if (f.adult) p.level = 2; p.items.push_back(std::move(i)); ask.what = A_NONE; tubeStop(); Section s = song ? MUSIC : MOVIES; if (at != s) go(s); play(S_OPEN); send(std::move(p), song ? L"%d song%s added." : L"%d video%s added.");
}
static void askTube(wstring link)
{
    if (progress.busy || planning) return tell(L"Still busy. Try again when this is done.", true); wstring w; bool given = !link.empty(); if (!given) link = clipText(); if (!tubeAddress(link, w)) w.clear();
    tubeStop(); tube.song = at == MUSIC || (at != MOVIES && w.find(L"//music.") != wstring::npos); ask.what = A_TUBE; ask.title = tube.song ? L"Song from YouTube" : L"Video from YouTube"; ask.note.clear(); ask.text = w; ask.wrong.clear(); ask.all = !w.empty(); play(S_OPEN); if (given && !w.empty() && tubeReady()) tubeLook();
}
static void askPool(wstring link)
{
    if (progress.busy || planning) return tell(L"Still busy. Try again when this is done.", true); wstring host; int n; bool given = !link.empty(); if (!given) link = clipText(); if (!poolAddress(link, host, n)) link.clear(); else link = L"https://" + host + L"/pools/" + std::to_wstring(n);
    poolStop(); ask.what = A_POOL; ask.title = L"Comic from e621"; ask.note.clear(); ask.text = link; ask.wrong.clear(); ask.all = !link.empty(); ask.fit = true; play(S_OPEN); if (given && !link.empty()) poolLook();
}
static wstring ratingText(const PoolFacts &f) { static const wchar_t *r[] = { L"explicit", L"questionable", L"safe" }; wstring s, top; int kinds = 0; for (auto k : r) if (auto i = f.ratings.find(k); i != f.ratings.end()) { if (top.empty()) top = k; kinds++; s += (s.empty() ? L"" : L", ") + std::to_wstring(i->second) + L" " + k; } return L"Rating " + top + (kinds > 1 ? L" (" + s + L")" : L""); }
static bool browse(vector<wstring> &out, bool folder)
{
    ComPtr<IFileOpenDialog> d; if (FAILED(CoCreateInstance(CLSID_FileOpenDialog, nullptr, CLSCTX_ALL, IID_PPV_ARGS(&d)))) return false; DWORD o; d->GetOptions(&o); d->SetOptions(o | FOS_FORCEFILESYSTEM | (folder ? FOS_PICKFOLDERS : FOS_ALLOWMULTISELECT | FOS_FILEMUSTEXIST));
    static wstring spec[6]; vector<COMDLG_FILTERSPEC> f; if (!folder) {
        static const Kind of[] = { PHOTOS, SONGS, FILMS, BOOKKIND }; wstring every; for (int i = 0; i < 4; i++) { wstring s = kindInfo[of[i]].ext; spec[i] = L"*."; if (*alsoExt[of[i]]) s += wstring(L" ") + alsoExt[of[i]]; for (wchar_t c : s) spec[i] += c == L' ' ? L";*." : wstring(1, c); every += (i ? L";" : L"") + spec[i]; } for (auto &s : systems) for (const wchar_t *c = s.ext; *c; ) { wstring w; while (*c && *c != L' ') w += *c++; if (*c) c++; if ((spec[4] + L";").find(L"*." + w + L";") == wstring::npos) spec[4] += (spec[4].empty() ? L"*." : L";*.") + w; } if (spec[4].find(L"*.7z") == wstring::npos) spec[4] += L";*.7z;*.rar"; spec[5] = L"*.bin;*.rom;*.zip"; static wstring any; any = every + L";" + spec[4] + L";*.rom";
        f.push_back({ L"Everything that can be uploaded", any.c_str() }); static const wchar_t *n[] = { L"Pictures", L"Music", L"Films", L"Books and comics", L"Games", L"BIOS files" }; for (int i = 0; i < 6; i++) f.push_back({ n[i], spec[i].c_str() }); f.push_back({ L"All files", L"*.*" });
        d->SetFileTypes((UINT)f.size(), f.data()); d->SetFileTypeIndex(at < CARDPAGE ? at + 2 : 1); d->SetTitle(L"Upload to the SF3000"); d->SetOkButtonLabel(L"Upload"); } else { d->SetTitle(L"Save a copy on this PC"); d->SetOkButtonLabel(L"Save here"); }
    ComPtr<IShellItemArray> l; if (d->Show(win) != S_OK || FAILED(d->GetResults(&l))) return false; DWORD n = 0; l->GetCount(&n); for (DWORD i = 0; i < n; i++) { ComPtr<IShellItem> it; PWSTR p; if (SUCCEEDED(l->GetItemAt(i, &it)) && SUCCEEDED(it->GetDisplayName(SIGDN_FILESYSPATH, &p))) { out.push_back(p); CoTaskMemFree(p); } } return !out.empty();
}
static wstring testPicture; static bool browsePicture(wstring &out)
{
    if (testing) { out = testPicture; return !out.empty(); } ComPtr<IFileOpenDialog> d; if (FAILED(CoCreateInstance(CLSID_FileOpenDialog, nullptr, CLSCTX_ALL, IID_PPV_ARGS(&d)))) return false; static wstring spec; spec = L"*."; for (wchar_t c : wstring(kindInfo[PHOTOS].ext) + L" " + alsoExt[PHOTOS]) spec += c == L' ' ? L";*." : wstring(1, c);
    COMDLG_FILTERSPEC f[] = { { L"Pictures", spec.c_str() }, { L"All files", L"*.*" } }; DWORD o; d->GetOptions(&o); d->SetOptions(o | FOS_FORCEFILESYSTEM | FOS_FILEMUSTEXIST); d->SetFileTypes(2, f); d->SetTitle(L"Choose a picture"); d->SetOkButtonLabel(L"Set picture"); ComPtr<IShellItem> i; PWSTR p; if (d->Show(win) != S_OK || FAILED(d->GetResult(&i)) || FAILED(i->GetDisplayName(SIGDN_FILESYSPATH, &p))) return false; out = p; CoTaskMemFree(p); return true;
}
static vector<wstring> chosenPaths() { vector<wstring> v; for (int i : shown) if (chosen.count(all[i].path)) v.push_back(all[i].path); return v; }
static vector<wstring> chosenFiles() { vector<wstring> v; for (int i : shown) if (chosen.count(all[i].path)) { v.push_back(all[i].path); v.insert(v.end(), all[i].with.begin(), all[i].with.end()); } return v; }
static const Entry *one() { if (chosen.size() == 1) for (int i : shown) if (chosen.count(all[i].path)) return &all[i]; return nullptr; }
static void open()
{
    if (at == GAMES || at == BIOSES) { auto e = one(); if (e && e->kind == GAME) enterGame(wstring(e->path)); return; }      // nothing on this PC opens them
    auto v = chosenPaths(); if (v.empty()) return; if (v.size() > 8) return tell(L"Choose 8 or fewer to open at once.", true); play(S_OPEN); if (testing) return tell(L"Opened " + v[0]);
    for (auto &p : v) if ((INT_PTR)ShellExecuteW(win, nullptr, p.c_str(), nullptr, nullptr, SW_SHOWNORMAL) <= 32) tell(L"No program on this PC opens that kind of file.", true);
}
static void save()
{
    vector<wstring> to; auto v = chosenPaths(); if (v.empty()) return; if (progress.busy) return tell(L"Still copying. Try again when this is done.", true); if (!browse(to, true)) return;
    vector<Entry> g; if (at == GAMES || at == BIOSES || at == MUSIC) for (int i : shown) if (chosen.count(all[i].path)) g.push_back(all[i]); Plan p = g.empty() ? planSave(v, to[0]) : planSaveGames(g, to[0]); wstring why; if (p.items.empty() && p.unread) return tell(L"The card could not be read.", true); if (p.items.empty()) return tell(L"Already in that folder."); if (!freeEnough(to[0], p.full, why)) return tell(why, true); startJob(std::move(p), L"%d file%s saved to this PC.");
}
static void mark(int level)
{
    if (chosen.empty()) return; if (!card.flags) { play(S_BACK); return tell(L"Update the console's menu first.", true); }
    Marks m; for (int i : shown) if (chosen.count(all[i].path)) m.push_back({ all[i].path, level || all[i].own > 0 ? level : -1 }); wstring why = setMarks(card.root, serial, m); if (!why.empty()) { play(S_BACK); return tell(L"Not marked: " + why + L".", true); }
    for (int i : shown) if (chosen.count(all[i].path)) all[i].level = level; play(S_OPEN); static const wchar_t *t[] = { L"for everyone", L"as Teen", L"as Adult" };
    tell((m.size() == 1 ? wstring(L"Marked ") : plural(m.size(), L"file") + L" marked ") + t[level] + L"." + (level && !card.lock ? L" Set a passcode on the Card page to lock " + wstring(m.size() == 1 ? L"it." : L"them.") : L""));
}
static wstring backupTo; static void backup()
{
    if (progress.busy) return tell(L"Still copying. Try again when this is done.", true); PWSTR d; wstring dir = backupTo; if (dir.empty() && SUCCEEDED(SHGetKnownFolderPath(FOLDERID_Documents, 0, nullptr, &d))) { dir = d; CoTaskMemFree(d); } if (dir.empty()) return;
    SYSTEMTIME t; GetLocalTime(&t); wchar_t n[80]; swprintf(n, 80, L"\\SF3001 backups\\%04d-%02d-%02d %02d.%02d.%02d", t.wYear, t.wMonth, t.wDay, t.wHour, t.wMinute, t.wSecond); dir += n;
    Plan p = planBackup(card.root, dir); wstring why; if (p.items.empty()) return p.unread ? tell(L"The saves could not be read.", true) : tell(L"There are no saves or settings on this card yet."); if (!freeEnough(dir, p.full, why)) return tell(why, true); play(S_OPEN); startJob(std::move(p), L"%d file%s backed up to Documents, SF3001 backups.");
}
static void remove()
{
    int ok = 0; DWORD err = 0; Marks gone;
    if (at == GAMES || at == BIOSES) {
        const wchar_t *what = at == BIOSES ? L"BIOS file" : inGame.empty() ? L"game" : L"save"; std::map<int, vector<wstring>> lists; wstring unlisted; vector<Entry> v; for (int i : shown) if (chosen.count(all[i].path) && !all[i].fixed && !missing(all[i])) v.push_back(all[i]); if (wstring why = cardIsOurs(card.root, serial); !why.empty()) { play(S_BACK); return tell(L"Not deleted: " + why + L".", true); }
        for (auto &e : v) { auto away = [&](const wstring &p) { SetFileAttributesW(p.c_str(), FILE_ATTRIBUTE_NORMAL); if (DeleteFileW(p.c_str()) || GetLastError() == ERROR_FILE_NOT_FOUND) return true; err = GetLastError(); return false; }; if (!away(e.path)) continue; bool good = true; for (auto &w : e.with) good &= away(w); ok += good; if (e.kind == GAME) { auto name = [&](const wstring &p) { wstring h = card.root + systems[e.sys].folder + L"\\"; if (!_wcsnicmp(p.c_str(), h.c_str(), h.size())) lists[e.sys].push_back(p.substr(h.size())); }; name(e.path); for (auto &w : e.with) name(w); wstring d = e.path.substr(0, e.path.rfind(L'\\')); if (std::count(d.begin() + card.root.size(), d.end(), L'\\')) RemoveDirectoryW(d.c_str()); } }      // its own folder goes too, if it is empty now
        for (auto &[s, l] : lists) if (wstring w = originalList(card.root, s, {}, l); !w.empty()) unlisted = w;
        if (!unlisted.empty()) { chosen.clear(); play(S_BACK); tell(plural(ok, what) + L" deleted. The Original menu's list was not changed: " + unlisted + L".", true); look(); findNow(); return; }
        chosen.clear(); play(S_BACK); tell(plural(ok, what) + L" deleted." + (err ? L" Some were not: " + errorText(err) + L"." : L""), err != 0); look(); findNow(); return; }
    for (int i : shown) if (chosen.count(all[i].path)) { const Entry &e = all[i]; SetFileAttributesW(e.path.c_str(), FILE_ATTRIBUTE_NORMAL); if (!DeleteFileW(e.path.c_str())) { err = GetLastError(); continue; } ok++; gone.push_back({ e.path, -1 }); if (e.kind == SONGS && !coverShared(e.path)) for (auto &w : e.with) { SetFileAttributesW(w.c_str(), FILE_ATTRIBUTE_NORMAL); DeleteFileW(w.c_str()); } } setMarks(card.root, serial, gone);
    chosen.clear(); play(S_BACK); if (err) tell(plural(ok, L"file") + L" deleted. Some were not: " + errorText(err) + L".", true); else tell(plural(ok, L"file") + L" deleted."); look(); findNow();
}
static void askDelete()
{
    if (chosen.empty()) return; unsigned long long b = 0; for (int i : shown) if (chosen.count(all[i].path)) b += all[i].size; auto e = one();
    if (at == GAMES || at == BIOSES) {
        if (e && e->fixed) { play(S_BACK); return tell(L"This one came with the console, so it stays."); } const wchar_t *what = at == BIOSES ? L"BIOS file" : inGame.empty() ? L"game" : L"save"; size_t n = chosen.size();
        ask = { A_DELETE, (n == 1 ? wstring(L"Delete this ") + what : L"Delete " + plural(n, what)) + L" from the card?", (e ? e->name + L"  \u00b7  " : L"") + sizeText(b), L"", at == GAMES && inGame.empty() ? (n == 1 ? L"This cannot be undone. Its saves stay." : L"This cannot be undone. Their saves stay.") : L"" }; play(S_OPEN); return; }
    ask = { A_DELETE, e ? L"Delete this file from the card?" : L"Delete " + plural(chosen.size(), L"file") + L" from the card?", (e ? e->name + L"  \u00b7  " : L"") + sizeText(b), L"", L"" }; play(S_OPEN);
}
static void cover()      // a picture for the chosen songs
{
    if (chosen.empty() || at != MUSIC) return; if (!card.covers) { play(S_BACK); return tell(L"Update the console's menu first.", true); } if (progress.busy || planning) return tell(L"Still busy. Try again when this is done.", true); auto v = chosenPaths(); wstring f; vector<BYTE> j; if (!browsePicture(f)) return;
    if (wstring why = makeCover(f, j); !why.empty()) { play(S_BACK); return tell(L"Picture not set: " + why + L".", true); } if (progress.busy) return tell(L"Still busy. Try again when this is done.", true); play(S_OPEN); setCovers(card.root, serial, v, j);
}
static Slim slim; static void askSmaller()      // what would it bring? Reading that takes a moment
{
    vector<Entry> v; for (int i : shown) if (chosen.count(all[i].path) && (all[i].kind != BOOKKIND || all[i].ext == L"pdf" || all[i].ext == L"epub")) v.push_back(all[i]); if (at != MUSIC && at != MOVIES && at != BOOKS) return;
    if (v.empty()) { play(S_BACK); return tell(L"Only PDF and EPUB books can be made smaller.", true); } if (progress.busy || planning) return tell(L"Still busy. Try again when this is done.", true); planning = true; planFrom = now; progress.cancel = false;
    std::thread([v = std::move(v)]() mutable { CoInitializeEx(nullptr, COINIT_MULTITHREADED); auto s = new Slim(lookSlim(std::move(v))); CoUninitialize(); if (!PostMessageW(win, MSG_SLIM, 0, (LPARAM)s)) delete s; }).detach();
}
static void slimCome(Slim *s)
{
    planning = false; slim = std::move(*s); delete s; if (card.root.empty() || ask.what != A_NONE || progress.cancel) return; size_t n = slim.list.size(); int k = slim.list[0].kind; if (slim.known && slim.least >= slim.now) { play(S_BACK); return tell(n == 1 ? L"This is small already." : L"These are small already."); }
    const wchar_t *w = k == SONGS ? L"song" : k == FILMS ? L"film" : L"book"; ask = { A_SLIM, n == 1 ? wstring(L"Make this ") + w + L" smaller?" : L"Make " + plural(n, w) + L" smaller?", n == 1 ? slim.list[0].name : L"" }; play(S_OPEN);
}
static void slimStart(bool least) { ask.what = A_NONE; if (progress.busy) return tell(L"Still busy. Try again when this is done.", true); play(S_OPEN); chosen.clear(); makeSlim(card.root, serial, std::move(slim.list), least); }
static void uncover()
{
    if (progress.busy) return tell(L"Still busy. Try again when this is done.", true); if (wstring why = cardIsOurs(card.root, serial); !why.empty()) { play(S_BACK); return tell(L"Not removed: " + why + L".", true); } DWORD err = 0; for (int i : shown) if (all[i].kind == SONGS && chosen.count(all[i].path)) for (auto &w : all[i].with) { SetFileAttributesW(w.c_str(), FILE_ATTRIBUTE_NORMAL); if (!DeleteFileW(w.c_str()) && GetLastError() != ERROR_FILE_NOT_FOUND) err = GetLastError(); }
    play(S_BACK); if (err) tell(L"Not removed: " + errorText(err) + L".", true); else tell(L"Picture removed."); look();
}
static void askRename() { if (auto e = one(); e && e->kind < KINDS) { ask = { A_RENAME, L"Rename", L"", e->name, L"", true }; play(S_OPEN); } }
static void askPin() { if (!lockKnown(card.root)) return tell(L"Update the console's menu first.", true); ask = { A_PIN, card.lock ? L"Change passcode" : L"Set passcode" }; play(S_OPEN); }
static void pinSave(wstring pin)
{
    bool had = card.lock; for (int i = 0; i < 100 && clockBusy; i++) Sleep(20); wstring why = setLock(card.root, serial, pin); if (!why.empty()) { ask.wrong = L"Not saved: " + why + L"."; play(S_BACK); return; }
    ask.what = A_NONE; ask.text.clear(); card.lock = !pin.empty(); play(S_OPEN); tell(pin.empty() ? L"Passcode turned off." : had ? L"Passcode changed." : card.age.empty() ? L"Passcode set." : L"Passcode set. Choose the age on the console, in Settings.");
}
// ---- cleaning up
static Clutter clutter;
static void askClean()
{
    if (progress.busy || planning) return tell(L"Still busy. Try again when this is done.", true); planning = true;
    std::thread([r = card.root] { auto c = new Clutter(findClutter(r)); if (!PostMessageW(win, MSG_CLEAN, 0, (LPARAM)c)) delete c; }).detach();
}
static void cleanCome(Clutter *c)
{
    planning = false; clutter = std::move(*c); delete c; if (card.root.empty() || ask.what != A_NONE) return; if (clutter.files.empty() && clutter.folders.empty()) { tidy = true; messy = false; return tell(L"Nothing to clean up."); }
    unsigned long long n = 0; wstring l; for (auto &f : clutter.files) l += (l.empty() ? L"" : L", ") + f.first, n += f.second; if (n) l += L" (" + sizeText(n) + L")"; size_t k = clutter.folders.size();
    if (k) l += (l.empty() ? L"" : L", ") + (k == 1 ? L"the empty folder " + clutter.folders[0] : std::to_wstring(k) + L" empty folders" + (_wtoi(clutter.folders.back().c_str()) - _wtoi(clutter.folders.front().c_str()) + 1 == (int)k ? L" (" + clutter.folders.front() + L" to " + clutter.folders.back() + L")" : L"")); ask = { A_CLEAN, L"Clean up the card?", l }; play(S_OPEN);
}
// ---- new versions
static Update news; static int newsStep, haveBuild, oldBuild = -1; static bool newsOffer, goOn; static wstring selfArgs;      // newsStep: 1 looking, 2 known. goOn: the app has just been replaced, the console is next
static bool newApp() { return newsStep == 2 && news.error.empty() && versionNumber(news.app) > versionNumber(L"" APP_VERSION); }
static bool newConsole() { return newsStep == 2 && news.error.empty() && news.build > haveBuild; }
static void newsLook() { if (newsStep == 1 || (testing && updateSite.empty())) return; newsStep = 1; std::thread([] { CoInitializeEx(nullptr, COINIT_MULTITHREADED); auto u = new Update(lookUpUpdate()); CoUninitialize(); if (!PostMessageW(win, MSG_NEWS, 0, (LPARAM)u)) delete u; }).detach(); }
static void newsCard() { haveBuild = cardBuild(card.root); if (!newsStep) newsLook(); else if (newsStep == 2) newsOffer = true; }
static wstring newsTitle() { return newsStep == 1 ? L"Looking for updates..." : newConsole() ? L"Update " + std::to_wstring(news.build) + L" is ready" : newApp() ? L"App update " + news.app + L" is ready" : news.error.empty() ? L"Up to date" : L"Could not check for updates"; }
static void askUpdate() { haveBuild = cardBuild(card.root); oldBuild = previousBuild(card.root); newsOffer = false; ask = { A_UPDATE, L"" }; play(S_OPEN); if (newsStep != 2 || !news.error.empty()) newsLook(); }
static void updateStart() { if (progress.busy) return tell(L"Still busy. Try again when this is done.", true); ask.what = A_NONE; play(S_OPEN); for (int i = 0; i < 100 && clockBusy; i++) Sleep(20); if (newApp()) updateApp(news, [](wstring f) { PostMessageW(win, MSG_NEWAPP, 0, (LPARAM) new wstring(f)); }); else if (newConsole()) updateCard(card.root, serial, news); }
static void newsCome(Update *u)
{
    news = std::move(*u); delete u; newsStep = 2; if (card.root.empty()) { newsOffer = true; return; } haveBuild = cardBuild(card.root);
    if (goOn) { goOn = newsOffer = false; if (newConsole()) { for (int i = 0; i < 100 && clockBusy; i++) Sleep(20); updateCard(card.root, serial, news); } else tell(L"The app is up to date."); } else if (ask.what != A_UPDATE) newsOffer = newApp() || (newConsole() && news.build != skippedBuild(card.root));
}
static void newAppStart(const wstring &f)      // the downloaded program takes over: it waits until this one has ended, swaps the file and starts it
{
    wchar_t me[MAX_PATH]; GetModuleFileNameW(nullptr, me, MAX_PATH); wstring cmd = L"\"" + f + L"\" --replace \"" + me + L"\" --after " + std::to_wstring(GetCurrentProcessId()) + selfArgs; STARTUPINFOW si = { sizeof si }; PROCESS_INFORMATION pi;
    if (!CreateProcessW(f.c_str(), cmd.data(), nullptr, nullptr, FALSE, 0, nullptr, nullptr, &si, &pi)) return tell(L"Not updated: " + errorText(GetLastError()) + L".", true); AllowSetForegroundWindow(pi.dwProcessId); CloseHandle(pi.hThread); CloseHandle(pi.hProcess); DestroyWindow(win);
}
static void pinOnly() { if (ask.what != A_PIN) return; std::erase_if(ask.text, [](wchar_t c) { return c < L'0' || c > L'9'; }); if (ask.text.size() > 4) ask.text.resize(4); }
static void answer(bool yes)
{
    if (yes && ask.what == A_UPDATE && (newApp() || newConsole())) return updateStart();
    if (yes && ask.what == A_UPDATE) { ask.what = A_NONE; play(S_BACK); return; }
    if (yes && ask.what == A_CLEAN) { if (progress.busy) return tell(L"Still busy. Try again when this is done.", true); ask.what = A_NONE; play(S_OPEN); for (int i = 0; i < 100 && clockBusy; i++) Sleep(20); cleanCard(card.root, serial, clutter); return; }
    if (yes && ask.what == A_SLIM) return slimStart(false);
    if (yes && ask.what == A_COVER) { ask.what = A_NONE; Plan p = std::move(ask.plan); return begin(std::move(p), true); }
    if (yes && ask.what == A_AGE) return sendFor(std::max(ask.plan.level, 0));
    if (yes && ask.what == A_PIN) { if (ask.text.size() < 4) { ask.wrong = L"Four digits."; play(S_BACK); return; } return pinSave(ask.text); }
    if (yes && ask.what == A_RENAME) { auto e = one(); if (e) { wstring why = renameEntry(card.root, *e, ask.text); if (!why.empty()) { ask.wrong = why; play(S_BACK); return; } chosen.clear(); look(); play(S_OPEN); } ask.what = A_NONE; }
    else if (yes && ask.what == A_DELETE) { ask.what = A_NONE; remove(); }
    else if (yes && ask.what == A_SIZE) { ask.what = A_NONE; choose(ask.plan, true); begin(std::move(ask.plan)); }
    else if (yes && ask.what == A_COMIC) { if (ask.text.find_first_not_of(L" .") == wstring::npos) { ask.wrong = L"Give the comic a name."; play(S_BACK); return; } ask.what = A_NONE; Item i; i.pages = std::move(ask.plan.comic); unsigned long long b = 0; for (auto &p : i.pages) { WIN32_FILE_ATTRIBUTE_DATA d; if (GetFileAttributesExW(p.c_str(), GetFileExInfoStandard, &d)) b += (unsigned long long)d.nFileSizeHigh << 32 | d.nFileSizeLow; } makeBook(ask.text, std::move(i), b); }
    else if (yes && ask.what == A_POOL) { if (pool.step == 1) return; if (!pool.step) return poolLook(); ask.what = A_NONE; Item i; i.pool = pool.f.pool; makeBook(pool.f.title, std::move(i), pool.f.bytes); poolStop(); }
    else if (yes && ask.what == A_TUBE) { if (tube.step == 1) return; if (!tube.step) return tubeLook(); tubeGo(tubeSong()); }
    else { lookStop(); ask.what = A_NONE; play(S_BACK); }
}
static void other(int n)      // the button in between
{
    if (ask.what == A_AGE) return sendFor(n);
    if (ask.what == A_SLIM) return slimStart(true);
    if (ask.what == A_TUBE) { if (tube.step == 2) tubeGo(!tubeSong()); return; }
    if (ask.what == A_COVER) { wstring f; vector<BYTE> j; if (!browsePicture(f) || ask.what != A_COVER) return; if (wstring why = makeCover(f, j); !why.empty()) { why[0] = towupper(why[0]); ask.wrong = why + L"."; play(S_BACK); return; } ask.what = A_NONE; Plan p = std::move(ask.plan); p.cover = std::move(j); return begin(std::move(p), true); }
    if (ask.what == A_CONSOLE) { ask.what = A_NONE; auto p = ask.paths; upload(p, false, n); return; }
    if (ask.what == A_PIN) return pinSave(L"");
    if (ask.what == A_UPDATE) { if (progress.busy) return tell(L"Still busy. Try again when this is done.", true); ask.what = A_NONE; play(S_OPEN); goBack(card.root, serial); return; }
    if (ask.what == A_SIZE) { ask.what = A_NONE; choose(ask.plan, false); begin(std::move(ask.plan)); } else if (ask.what == A_COMIC) { ask.what = A_NONE; auto p = ask.paths; upload(p, true); }
}
static void reveal() { auto v = chosenPaths(); if (v.empty() || testing) return; if (auto l = ILCreateFromPathW(v[0].c_str())) { SHOpenFolderAndSelectItems(l, 0, nullptr, 0); ILFree(l); } }
static void ejectNow()      // a program on the card keeps the card busy, so a copy on the PC takes over and does it
{
    if (progress.busy) return tell(L"Still copying. Eject when this is done.", true); wchar_t me[MAX_PATH], dir[MAX_PATH]; GetModuleFileNameW(nullptr, me, MAX_PATH); GetTempPathW(MAX_PATH, dir); wstring to = wstring(dir) + L"SF3001"; CreateDirectoryW(to.c_str(), nullptr); to += L"\\SF3001.exe";
    if (GetDriveTypeW(card.root.c_str()) != DRIVE_REMOVABLE) return tell(L"This is not a removable card, so there is nothing to eject.", true);
    if (_wcsicmp(me, to.c_str()) && !CopyFileW(me, to.c_str(), FALSE) && GetFileAttributesW(to.c_str()) == INVALID_FILE_ATTRIBUTES) return tell(L"Could not get ready to eject: " + errorText(GetLastError()) + L".", true);
    for (int i = 0; i < 100 && clockBusy; i++) Sleep(20); setConsoleClock(card.root, serial); wstring cmd = L"\"" + to + L"\" --eject " + card.root.substr(0, 2) + L" --after " + std::to_wstring(GetCurrentProcessId()); STARTUPINFOW si = { sizeof si }; PROCESS_INFORMATION pi;
    if (!CreateProcessW(to.c_str(), cmd.data(), nullptr, nullptr, FALSE, 0, nullptr, dir, &si, &pi)) return tell(L"Could not eject: " + errorText(GetLastError()) + L".", true);
    AllowSetForegroundWindow(pi.dwProcessId); CloseHandle(pi.hThread); CloseHandle(pi.hProcess); DestroyWindow(win);
}
static wstring ejectRoot; static std::atomic<int> ejectState;      // 1 working, 2 done, 3 failed
static void ejectBegin()
{
    ejectState = 1; ejectNote = L"Ejecting..."; ejected = true; CloseHandle(CreateThread(nullptr, 0, [](void *) -> DWORD { static wstring why; why.clear(); bool ok = ejectCard(ejectRoot, why); { std::lock_guard g(progress.lock); progress.line = why; } ejectState = ok ? 2 : 3; return 0; }, nullptr, 0, nullptr));
}
static void paste()
{
    if (card.root.empty()) return; wstring link = clipText(), host; int num; if (poolAddress(link, host, num)) return askPool(link); if (tubeAddress(link, host)) return askTube(link); if (!OpenClipboard(win)) return; vector<wstring> v; wstring temp; if (HANDLE h = GetClipboardData(CF_HDROP)) { auto d = (HDROP)h; UINT n = DragQueryFileW(d, ~0u, nullptr, 0); for (UINT i = 0; i < n; i++) { wstring s(DragQueryFileW(d, i, nullptr, 0), 0); DragQueryFileW(d, i, s.data(), (UINT)s.size() + 1); v.push_back(s); } }
    else if (HBITMAP b = (HBITMAP)GetClipboardData(CF_BITMAP)) {
        wchar_t dir[MAX_PATH]; GetTempPathW(MAX_PATH, dir); SYSTEMTIME t; GetLocalTime(&t); wchar_t n[80]; swprintf(n, 80, L"Pasted %04d-%02d-%02d %02d.%02d.%02d.png", t.wYear, t.wMonth, t.wDay, t.wHour, t.wMinute, t.wSecond); temp = wstring(dir) + n;
        ComPtr<IWICBitmap> w; ComPtr<IWICStream> s; ComPtr<IWICBitmapEncoder> e; ComPtr<IWICBitmapFrameEncode> f; HRESULT r = wic->CreateBitmapFromHBITMAP(b, nullptr, WICBitmapIgnoreAlpha, &w); if (SUCCEEDED(r)) r = wic->CreateStream(&s); if (SUCCEEDED(r)) r = s->InitializeFromFilename(temp.c_str(), GENERIC_WRITE); if (SUCCEEDED(r)) r = wic->CreateEncoder(GUID_ContainerFormatPng, nullptr, &e); if (SUCCEEDED(r)) r = e->Initialize(s.Get(), WICBitmapEncoderNoCache); if (SUCCEEDED(r)) r = e->CreateNewFrame(&f, nullptr); if (SUCCEEDED(r)) r = f->Initialize(nullptr); WICPixelFormatGUID pf = GUID_WICPixelFormat24bppBGR; if (SUCCEEDED(r)) r = f->SetPixelFormat(&pf); if (SUCCEEDED(r)) r = f->WriteSource(w.Get(), nullptr); if (SUCCEEDED(r)) r = f->Commit(); if (SUCCEEDED(r)) r = e->Commit(); if (SUCCEEDED(r)) v.push_back(temp);
    }
    CloseClipboard(); if (v.empty()) tell(L"There is no picture or file to paste."); else upload(v);
}
static void askConsole()      // the consoles that have games here
{
    int n[SYSTEMS] = {}, sum = 0; for (auto &e : all) if (e.kind == GAME) n[e.sys]++, sum++; menu.it = { { L"All consoles  " + std::to_wstring(sum), PICK, console < 0 } }; for (int i = 0; i < SYSTEMS; i++) if (n[i]) menu.it.push_back({ systems[i].name + (L"  " + std::to_wstring(n[i])), PICK + 1 + i, console == i });
    menu.x = VW - 40 - 210; menu.y = 206; menu.on = true; play(S_OPEN);
}
static void doAct(int a)
{
    if (a >= PICK) { console = a - PICK - 1; chosen.clear(); focus = anchor = -1; changed = now; scroll[GAMES] = {}; filter(); play(S_SLIDE); return; }
    switch (a) { case OPEN: open(); break; case SAVE: save(); break; case RENAME: askRename(); break; case REMOVE: askDelete(); break; case REVEAL: reveal(); break; case SELECT_ALL: for (int i : shown) if (!missing(all[i])) chosen.insert(all[i].path); play(S_MOVE); break; case UPLOAD: { vector<wstring> v; if (browse(v, false)) upload(v); } break; case EJECT: ejectNow(); break; case BACKUP: backup(); break; case SOURCE: if (at == BOOKS) askPool(L""); else askTube(L""); break; case TO_COMIC: comicOfChosen(); break; case PASSCODE: askPin(); break; case UPDATE: askUpdate(); break; case CLEAN: askClean(); break; case LEAVE: leaveGame(); break; case CONSOLE: askConsole(); break; case COVER: cover(); break; case UNCOVER: uncover(); break; case SMALLER: askSmaller(); break; case MARK: case MARK_TEEN: case MARK_ADULT: mark(a - MARK); break; }
}

// ---- the picture
static wstring dateText(long long t) { FILETIME f = { (DWORD)t, (DWORD)(t >> 32) }, l; SYSTEMTIME s; FileTimeToLocalFileTime(&f, &l); FileTimeToSystemTime(&l, &s); static const wchar_t *m[] = { L"Jan", L"Feb", L"Mar", L"Apr", L"May", L"Jun", L"Jul", L"Aug", L"Sep", L"Oct", L"Nov", L"Dec" }; if (s.wMonth < 1 || s.wMonth > 12) return L""; return std::to_wstring(s.wDay) + L" " + m[s.wMonth - 1] + L" " + std::to_wstring(s.wYear); }
static void button(const wstring &s, float x, float y, float w, int act, int n = 0, bool strong = false, int ic = -1)
{
    bool h = isHot(act, n); ink(1, strong ? (h ? 1.f : .9f) : h ? .3f : .16f); fill(x, y, w, 32, 16); float tw = width(SMALL, s), x0 = x + (w - tw - (ic >= 0 ? 22 : 0)) / 2; if (ic >= 0) { icon(ic, x0 - 2, y + 7, 18, 1, 0); x0 += 22; }
    if (strong) { auto l = layout(SMALL, s, w); ink3(10, 14, 24, 1); dc->DrawTextLayout({ x0, y + 8 }, l.Get(), brush.Get()); } else text(SMALL, s, x0, y + 8, 1, 4000, LEFT, 0); zone(x, y, w, 32, act, n, s);
}
static float badge(int level, float x, float y, float a, bool right = false)      // who it is for, when not for everyone
{
    if (level < 1 || !card.flags) return 0; const wchar_t *s = level == 1 ? L"Teen" : L"Adult"; float w = width(SMALL, s) + 16; if (right) x -= w; ink3(10, 11, 16, a * .78f); fill(x, y, w, 22, 11); text(SMALL, s, x + 8, y + 3, a, 100, LEFT, 0); return w;
}
struct Shape { float tw, th, label, gap; bool cover; int cols; float w, h; };
static Shape shape()
{
    Shape s = lines() ? Shape{ 0, 52, 0, 6, true } : at == BOOKS ? Shape{ 148, 204, 44, 22, false } : at == MOVIES ? Shape{ 236, 134, 44, 20, true } : Shape{ 196, 124, 40, 18, true };
    float room = VW - 80; if (lines()) { s.cols = 1; s.w = room; } else { s.cols = std::max(1, (int)((room + s.gap) / (s.tw + s.gap))); s.w = (room - (s.cols - 1) * s.gap) / s.cols; if (s.w > s.tw * 1.6f) s.w = s.tw; s.th *= s.w / s.tw; } s.h = s.th + s.label; return s;
}
static const float TOP = 226;      // where the list begins
static void cell(int n, const Shape &s, float &x, float &y) { x = 40 + n % s.cols * (s.w + s.gap); y = TOP + n / s.cols * (s.h + s.gap) - scroll[at].now; }
static void edges(float a, float b)      // the list melts away at its top and bottom instead of being cut off
{
    static ComPtr<ID2D1LinearGradientBrush> g; static ID2D1DeviceContext *of; if (of != dc.Get()) { of = dc.Get(); D2D1_GRADIENT_STOP s[] = { { 0, D2D1::ColorF(0, 0, 0, 0) }, { .02f, D2D1::ColorF(0, 0, 0, 1) }, { .95f, D2D1::ColorF(0, 0, 0, 1) }, { 1, D2D1::ColorF(0, 0, 0, 0) } }; ComPtr<ID2D1GradientStopCollection> c; dc->CreateGradientStopCollection(s, 4, &c); dc->CreateLinearGradientBrush(D2D1::LinearGradientBrushProperties({ 0, 0 }, { 0, 1 }), c.Get(), g.ReleaseAndGetAddressOf()); }
    if (g) { g->SetStartPoint({ 0, a }); g->SetEndPoint({ 0, b }); } dc->PushLayer(D2D1::LayerParameters(box(0, a, VW, b - a), nullptr, D2D1_ANTIALIAS_MODE_ALIASED, D2D1::IdentityMatrix(), 1, g.Get()), nullptr);
}
static void drawList(float in)
{
    Shape s = shape(); int total = (int)shown.size() + 1; int rows = (total + s.cols - 1) / s.cols; viewH = VH - TOP - 44; contentH = rows * (s.h + s.gap); auto &sc = scroll[at]; 
    if (keyed && focus >= 0) { keyed = false; float y = (focus + 1) / s.cols * (s.h + s.gap); if (y < sc.to) sc.to = y - 8; if (y + s.h > sc.to + viewH) sc.to = y + s.h - viewH + 8; }
    sc.to = std::clamp(sc.to, 0.f, std::max(0.f, contentH - viewH)); float d = sc.to - sc.now; sc.now = fabsf(d) < .3f ? sc.to : sc.now + d * (1 - expf(-(float)dt * 16));
    edges(TOP - 12, TOP + viewH + 8);
    int from = std::max(0, (int)((sc.now - 12) / (s.h + s.gap)) * s.cols), to = std::min(total, (int)((sc.now + viewH + 20) / (s.h + s.gap) + 1) * s.cols);
    for (int n = to - 1; n >= from; n--) {      // backwards, so that the pictures on top are asked for last and made first
        float x, y; cell(n, s, x, y); float a = in * ease((float)(now - changed) * 5 - (n - from) * .03f); y += (1 - a) * 14; bool up = !n, h = up ? isHot(UPLOAD) : isHot(ITEM, n - 1);
        if (up && !inGame.empty()) if (auto g = theGame()) {      // whose saves these are
            float fw = std::min(300.f, s.w * .42f); icon(I_PAD, x + 13, y + 12, 28, a); text(MID, g->name, x + 56, y + 16, a, s.w - fw - 80); text(SMALL, systems[g->sys].name + wstring(card.mine.count(systems[g->sys].folder) || g->path.starts_with(card.root + L"roms") ? L"" : L", in the Original menu"), x + s.w - 16, y + 18, a * .7f, fw, RIGHT); continue; }
        if (up) {
            ink(1, a * (h ? .2f : .1f)); fill(x, y, s.w, s.th, 10); ink(1, a * (h ? .9f : .5f)); frame(x, y, s.w, s.th, 10, 1.4f); static const wchar_t *t[] = { L"Upload pictures", L"Upload music", L"Upload films", L"Upload books", L"Upload games", L"Upload BIOS files" };
            if (lines()) { icon(I_UPLOAD, x + 14, y + 13, 26, a); text(MID, t[at], x + 56, y + 16, a); } else { float k = std::min(54.f, s.th * .36f); icon(I_UPLOAD, x + (s.w - k) / 2, y + s.th / 2 - k * .8f, k, a); text(SMALL, t[at], x + s.w / 2, y + s.th / 2 + k * .36f, a, s.w - 12, CENTRE); }
            if (y + s.h > TOP - 12) zone(x, y, s.w, s.th, UPLOAD, 0, t[at]); continue; }
        const Entry &e = all[shown[n - 1]]; bool sel = chosen.count(e.path) > 0, foc = focus == n - 1; auto p = pics.find(thumbKey(e)); if (p == pics.end() && (e.kind < KINDS || (e.kind == SAVED && e.with.size() && e.with[0].ends_with(L".png")))) thumbWant(e); bool has = p != pics.end() && p->second.b; if (p != pics.end()) p->second.used = now;
        if (has) { auto &i = p->second.in; i = std::min(1.f, i + (float)dt * 5); }
        if (at == GAMES || at == BIOSES) {
            bool gone = missing(e), hh = gone ? isHot(UPLOAD, n) : h; ink(sel ? 1.f : 0.f, a * (sel ? .24f : .16f)); if (hh && !sel) ink(1, a * .12f); fill(x, y, s.w, s.th, 10); if (has) picture(p->second, x + 6, y + 6, 54, 40, 5, a * p->second.in, true); else if (e.kind == BIOSFILE && !gone) icon(I_TICK, x + 14, y + 13, 26, a * .9f); else icon(kindIcon[e.kind], x + 14, y + 13, 26, a * (gone ? .35f : .7f)); float tx = x + (has ? 74 : 56), rx = x + s.w - 16;
            if (e.kind == BIOSFILE) { float fw = s.w * .46f; text(SMALL, e.folder, rx, y + 18, a * .6f, fw, RIGHT); text(MID, e.name, tx, y + 16, a * (gone ? .7f : 1), rx - fw - tx - 10); }
            else { rx -= text(SMALL, sizeText(e.size), rx, y + 18, a * .6f, 90, RIGHT) + 20; if (e.kind == SAVED) rx -= text(SMALL, dateText(e.time), rx, y + 18, a * .6f, 100, RIGHT) + 20; else if (e.saves) rx -= text(SMALL, plural(e.saves, L"save"), rx, y + 18, a * .9f, 80, RIGHT) + 20; float fw = std::min(170.f, s.w * .24f), used = text(SMALL, e.folder, rx, y + 18, a * .6f, fw, RIGHT); text(MID, e.name, tx, y + 16, a, std::max(60.f, rx - used - tx - 16)); }
            if (gone) { if (foc) { ink(1, a * .5f); frame(x - 2, y - 2, s.w + 4, s.th + 4, 10, 1.4f); } float t = std::max(y, TOP - 12), b = std::min(y + s.h, VH - 36); if (b > t) zone(x, t, s.w, b - t, UPLOAD, n, e.name); continue; }
        } else if (at == MUSIC) {
            ink(sel ? 1.f : 0.f, a * (sel ? .24f : h ? .3f : .16f)); if (h && !sel) ink(1, a * .12f); fill(x, y, s.w, s.th, 10); if (has) picture(p->second, x + 6, y + 6, 40, 40, 5, a * p->second.in, true); else icon(I_NOTE, x + 14, y + 13, 26, a * .7f);
            float rx = x + s.w - 16; rx -= text(SMALL, sizeText(e.size), rx, y + 18, a * .6f, 200, RIGHT) + 24; if (float b = badge(e.level, rx, y + 15, a, true)) rx -= b + 16; float fw = std::min(280.f, s.w * .35f); if (!e.folder.empty()) text(SMALL, e.folder, rx, y + 18, a * .6f, fw, RIGHT); text(MID, e.name, x + 56, y + 16, a, std::max(60.f, rx - (e.folder.empty() ? 0 : fw) - x - 70));
        } else {
            float g = h ? 3.f : 0; if (has) picture(p->second, x - g, y - g, s.w + 2 * g, s.th + 2 * g, 8, a * p->second.in, s.cover); else { ink3(10, 11, 16, a * .55f); fill(x - g, y - g, s.w + 2 * g, s.th + 2 * g, 8); float k = std::min(48.f, s.th * .4f); icon(kindIcon[e.kind], x + (s.w - k) / 2, y + (s.th - k) / 2, k, a * .45f); }
            if (e.kind == RECS || e.kind == FILMS) { ink(0, a * .5f); dc->FillEllipse({ { x + 20, y + s.th - 20 }, 13, 13 }, brush.Get()); icon(I_FILM, x + 12, y + s.th - 28, 16, a, 0); }
            text(SMALL, e.name, x + 2, y + s.th + 7, a, s.w - 4); text(SMALL, at == ALBUM ? dateText(e.time) : (at == BOOKS ? wstring(e.ext) : L"") == L"" ? sizeText(e.size) : [&] { wstring u = e.ext; CharUpperBuffW(u.data(), (DWORD)u.size()); return u + L"  \u00b7  " + sizeText(e.size); }(), x + 2, y + s.th + 23, a * .55f, s.w - 4);
        }
        if (!lines()) badge(e.level, x + 7, y + 7, a);
        if (sel) { ink(1, a); frame(x - 2.5f, y - 2.5f, s.w + 5, s.th + 5, 11, 2.6f); if (!lines()) icon(I_TICK, x + s.w - 30, y + 6, 24, a); } else if (foc) { ink(1, a * .5f); frame(x - 2, y - 2, s.w + 4, s.th + 4, 10, 1.4f); }
        float t = std::max(y, TOP - 12), b = std::min(y + s.h, VH - 36); if (b > t) zone(x, t, s.w, b - t, ITEM, n - 1, e.name);
    }
    if (shown.empty() && !scanning) { wstring m = !find.empty() ? L"Nothing here is called \u201c" + find + L"\u201d." : at == ALBUM && only == SHOTS ? L"No screenshots yet." : at == ALBUM && only == RECS ? L"No recordings yet." : !inGame.empty() ? L"No saves yet." : L"Nothing here yet."; float x, y; cell(1, s, x, y); if (lines()) text(MID, m, 56, y + 16, in * .7f, VW - 100); else if (s.cols > 2) text(MID, m, x + 14, y + s.th / 2 - 10, in * .7f, VW - x - 40); else text(MID, m, 40, y + (s.cols > 1 ? s.h : 0) + 24, in * .7f, VW - 80); }
    dc->PopLayer();
    if (contentH > viewH) { float h = std::max(36.f, viewH * viewH / contentH), y = TOP + (viewH - h) * sc.now / (contentH - viewH); bool on = isHot(BAR) || mouse.bar >= 0; ink(1, on ? .6f : .28f); fill(VW - 16, y, on ? 8.f : 5.f, h, 3); zone(VW - 24, TOP, 24, viewH, BAR); }
}
static void drawCard(float in)
{
    int rows = messy ? 5 : 4; float x = 60, w = std::min(VW - 120, 760.f), y = TOP - std::clamp(TOP + 172 + rows * 50 - VH, 0.f, 84.f); contentH = viewH = 1; unsigned long long by[SECTIONS] = {}, used = card.total - card.free; for (auto &e : all) by[kindInfo[e.kind].section] += e.size;
    text(BIG, sizeText(card.free) + L" free", x, y, in); text(SMALL, L"of " + sizeText(card.total) + L" on " + (card.root.size() == 3 ? card.root.substr(0, 2) : wstring(L"this folder")), x + width(BIG, sizeText(card.free) + L" free") + 12, y + 9, in * .6f); y += 42;
    ink(1, in * .14f); fill(x, y, w, 14, 7); by[GAMES] = gameBytes; unsigned long long rest = used; for (int i = 0; i <= GAMES; i++) rest -= std::min(rest, by[i]);
    if (card.total) { ink3(theme->c[2][0], theme->c[2][1], theme->c[2][2], in); float k = (float)((double)used / card.total) * w; fill(x, y, std::max(14.f, k), 14, 7); } y += 24; wstring l = L"Games " + sizeText(by[GAMES]) + L"    System " + sizeText(rest); for (int i = 0; i < GAMES; i++) if (by[i]) l += wstring(L"    ") + sectionName[i] + L" " + sizeText(by[i]); text(SMALL, l, x, y, in * .7f, w); y += 44;
    wstring status = newsStep == 2 && (newConsole() || newApp()) ? newsTitle() : haveBuild ? L"Build " + std::to_wstring(haveBuild) : wstring(L"Look for a new version");
    wstring guard = card.age.empty() ? L"Locks adult content on the console" : card.lock ? L"Parental controls: " + card.age : wstring(L"For Parental controls on the console");
    struct { int ic, act; const wchar_t *t, *n; } r[] = { { I_EJECT, EJECT, L"Eject the card", nullptr }, { I_SAVE, BACKUP, L"Back up saves and settings", L"To Documents on this PC" }, { I_LOCK, PASSCODE, card.lock ? L"Change passcode" : L"Set passcode", guard.c_str() }, { I_UPDATE, UPDATE, L"Updates", status.c_str() }, { I_CARD, CLEAN, L"Clean up", L"Removes files the console does not use" } };
    float gap = std::clamp((VH - y - 62) / rows, 50.f, 74.f), box = gap - 10, up = (64 - box) / 2;      // the last line has to stay in the window
    for (auto &i : r) { if (!rows--) break; bool h = isHot(i.act); ink(h ? 1.f : 0.f, in * (h ? .16f : .2f)); fill(x, y, w, box, 12); icon(i.ic, x + 18, y + 17 - up, 30, in); text(MID, i.t, x + 68, y + (i.n ? 13 : 22) - up, in, w - 84); if (i.n) text(SMALL, i.n, x + 68, y + 36 - up, in * .6f, w - 84); zone(x, y, w, box, i.act, 0, i.t); y += gap; }
    if (!clockOk && !clockSaid.empty()) { text(SMALL, clockSaid, x, y + 8, in * .75f, w); y += 26; }
    y += 6; const wchar_t *credit = L"SF3001 by LukieD4"; float k = std::max(1.f, std::min(VW, VH) * .027f / 22.5f); D2D1_MATRIX_3X2_F was; dc->GetTransform(&was); dc->SetTransform(D2D1::Matrix3x2F::Scale(k, k, { x, y }) * *D2D1::Matrix3x2F::ReinterpretBaseType(&was));      // LICENSE: at least 2.5% of the window
    text(BIG, credit, x, y, in * .9f); dc->SetTransform(was); text(SMALL, L"for Windows, " APP_VERSION, x + width(BIG, credit) * k + 12, y + 9 * k, in * .5f);
}
static void wrapped(const wstring &s, float x, float y, float w, float a, int f = SMALL) { auto l = layout(f, s, w); if (!l) return; l->SetWordWrapping(DWRITE_WORD_WRAPPING_WRAP); DWRITE_TRIMMING t = {}; l->SetTrimming(&t, nullptr); l->SetMaxHeight(200); ink(1, a); dc->DrawTextLayout({ x, y }, l.Get(), brush.Get()); }
static void field(const wstring &s, float x, float y, float w, bool allSel, bool active)
{
    ink(1, .14f); fill(x, y, w, 34, 8); ink(1, active ? .7f : .25f); frame(x, y, w, 34, 8, 1.2f); float tw = width(MID, s), off = std::max(0.f, tw - w + 26); dc->PushAxisAlignedClip(box(x + 8, y, w - 16, 34), D2D1_ANTIALIAS_MODE_ALIASED);
    if (allSel && !s.empty()) { ink(1, .3f); dc->FillRectangle(box(x + 10, y + 7, std::min(tw, w - 20), 21), brush.Get()); } text(MID, s, x + 10 - off, y + 7, 1, 4000, LEFT, 0); if (active && !allSel && fmod(now, 1.0) < .55) { ink(1, .9f); dc->FillRectangle(box(x + 11 - off + tw, y + 8, 1.4f, 19), brush.Get()); } dc->PopAxisAlignedClip();
}
static void drawAsk()
{
    static double seen; static bool toolsHere, vpn; if (ask.what == A_TUBE && (now - seen > 1 || seen > now)) { seen = now; toolsHere = tubeReady(); vpn = vpnOn(); }
    ink(0, .5f); dc->FillRectangle(box(0, 0, VW, VH), brush.Get()); zone(0, 0, VW, VH, NOTHING); bool isTube = ask.what == A_TUBE, fresh = isTube && !tube.step && ask.wrong.empty(), isPool = ask.what == A_POOL, age = ask.what == A_AGE, which = ask.what == A_CONSOLE; bool bare = isPool && !pool.step && ask.wrong.empty(), pin = ask.what == A_PIN; float w = std::min(isPool || isTube || age || which ? 540.f : pin ? 440.f : 500.f, VW - 40), h = isPool ? bare ? 208.f : 268.f : isTube ? fresh ? toolsHere && !vpn ? 172.f : toolsHere || !vpn ? 200.f : 224.f : 252.f : ask.what == A_COMIC ? 236.f : ask.what == A_CLEAN || ask.what == A_SLIM ? 204.f : which ? 346.f : 178.f, x = (VW - w) / 2, y = (VH - h) / 2, in = x + 28, iw = w - 56; ink3(14, 16, 24, .97f); fill(x, y, w, h, 20); ink(1, .14f); frame(x, y, w, h, 20, 1); text(MID, ask.title, in, y + 24, 1, iw, LEFT, 0);
    if (asksText()) { field(ask.text, in, y + 56, iw, ask.all, true); if ((isPool || isTube || pin) && ask.text.empty()) text(SMALL, pin ? L"Four digits" : isTube ? L"YouTube link" : L"e621 pool link", in + 14, y + 65, .45f, iw - 24, LEFT, 0); zone(in, y + 56, iw, 34, D_FIELD); }
    const wchar_t *yes = L"Delete", *alt = nullptr; float by = y + h - 52;
    auto tick = [&](float ty) { bool hh = isHot(D_SMALL); ink(1, ask.fit ? .9f : hh ? .3f : .16f); fill(in, ty, 18, 18, 5); if (ask.fit) { ink3(10, 14, 24, 1); dc->DrawLine({ in + 4.5f, ty + 9.5f }, { in + 8, ty + 13 }, brush.Get(), 2); dc->DrawLine({ in + 8, ty + 13 }, { in + 14, ty + 5.5f }, brush.Get(), 2); } text(SMALL, L"Size pages for the console", in + 28, ty + 1, hh ? 1.f : .85f, iw - 28, LEFT, 0); zone(in, ty - 4, iw, 26, D_SMALL, 0, L"Size pages for the console"); };
    switch (ask.what) {
        case A_PIN: { yes = L"Save"; if (card.lock) alt = L"Turn off"; static const wchar_t *key[] = { L"Up", L"Right", L"Down", L"Left", L"Y", L"B", L"A", L"X", L"L", L"R" }; wstring s; for (wchar_t c : ask.text) s += (s.empty() ? L"" : L"   ") + wstring(key[c - L'0']); if (!ask.wrong.empty()) text(SMALL, ask.wrong, in, y + 98, .85f, iw, LEFT, 0); else if (s.size()) text(SMALL, L"On the console:   " + s, in, y + 98, .6f, iw, LEFT, 0); } break;
        case A_UPDATE: { bool some = newApp() || newConsole(); yes = some ? L"Update" : L"OK"; if (oldBuild >= 0) alt = L"Go back"; text(MID, newsTitle(), in, y + 24, 1, iw, LEFT, 0); wstring n = !news.error.empty() && newsStep == 2 ? news.error + L"." : some ? news.notes : L"", b = haveBuild ? L"Build " + std::to_wstring(haveBuild) + L" is on the console" : wstring(); if (!n.empty()) n[0] = towupper(n[0]); if (n.empty()) n.swap(b);
            text(SMALL, n, in, y + 54, .85f, iw, LEFT, 0); text(SMALL, some ? sizeText((newApp() ? news.exe.size : 0) + (newConsole() ? news.firmware.size : 0)) + L" to download" : b, in, y + 78, .6f, iw, LEFT, 0); } break;
        case A_RENAME: yes = L"Rename"; text(SMALL, ask.wrong, in, y + 98, .85f, iw, LEFT, 0); break;
        case A_CLEAN: yes = L"Clean up"; wrapped(ask.note, in, y + 54, iw, .85f); text(SMALL, L"From the factory. This cannot be undone.", in, y + 104, .55f, iw, LEFT, 0); break;
        case A_DELETE: text(SMALL, ask.note, in, y + 54, .8f, iw, LEFT, 0); text(SMALL, ask.wrong.empty() ? L"This cannot be undone." : ask.wrong, in, y + 78, .55f, iw, LEFT, 0); break;
        case A_COVER: { yes = L"Upload"; alt = L"Set picture..."; float t = y + 54; if (!ask.note.empty()) { text(SMALL, ask.note, in, t, .85f, iw, LEFT, 0); t += 24; } text(SMALL, ask.wrong, in, t, .6f, iw, LEFT, 0); } break;
        case A_SLIM: { yes = L"Smaller"; alt = L"Smallest"; int k = slim.list.empty() ? SONGS : slim.list[0].kind; float t = y + 54; if (!ask.note.empty()) { text(SMALL, ask.note, in, t, .85f, iw, LEFT, 0); t += 24; }
            text(SMALL, L"Now " + sizeText(slim.now) + (!slim.known ? k == BOOKKIND ? L".   Only the pictures inside get smaller." : L"." : slim.less < slim.now ? L"      Smaller: about " + sizeText(slim.less) + L"      Smallest: about " + sizeText(slim.least) : L"      Smallest: about " + sizeText(slim.least)), in, t, .85f, iw, LEFT, 0); t += 24;
            text(SMALL, k == FILMS ? L"Keeps one sound track and no built-in subtitles." : L"", in, t, .55f, iw, LEFT, 0); if (k == FILMS) t += 20; text(SMALL, L"Replaces what is on the card. This cannot be undone.", in, t, .55f, iw, LEFT, 0); } break;
        case A_SIZE: yes = L"Make smaller"; alt = L"Keep as now"; text(SMALL, ask.note, in, y + 54, .85f, iw, LEFT, 0); text(SMALL, ask.wrong, in, y + 78, .6f, iw, LEFT, 0); break;
        case A_COMIC: yes = L"Make comic"; if (!ask.paths.empty()) alt = L"Add as photos"; text(SMALL, ask.wrong.empty() ? ask.note : ask.wrong, in, y + 102, .75f, iw, LEFT, 0); tick(y + 136); break;
        case A_POOL: { yes = pool.step == 2 ? L"Make comic" : L"Look up"; float t = y + 104;
            if (!ask.wrong.empty()) wrapped(ask.wrong, in, t, iw, .9f); else if (pool.step == 1) { float k = (float)fmod(now, 1.4) / 1.4f; text(SMALL, L"Looking it up...", in, t, .85f, iw, LEFT, 0); ink(1, .14f); fill(in, t + 28, iw, 4, 2); ink(1, .8f); fill(in + (iw - 90) * (.5f - .5f * cosf(k * 6.2832f)), t + 28, 90, 4, 2); }
            else if (pool.step == 2) { auto &f = pool.f; text(MID, f.title, in, t - 2, 1, iw, LEFT, 0); text(SMALL, plural(f.pages, L"page") + L", " + sizeText(f.bytes) + L" to download.  " + ratingText(f), in, t + 24, .8f, iw, LEFT, 0); wstring n; for (auto &e : all) if (e.kind == BOOKKIND && !_wcsicmp(e.name.c_str(), safeName(f.title).c_str())) n = L"Already on the card."; if (n.empty() && f.left) n = plural(f.left, L"page") + L" not available."; if (n.empty() && f.ratings.count(L"explicit") && !card.lock) n = L"No passcode is set."; text(SMALL, n, in, t + 45, .55f, iw, LEFT, 0); }
            tick(y + h - 90); } break;
        case A_TUBE: { bool song = tubeSong(); yes = tube.step != 2 ? L"Look up" : song ? L"Get song" : L"Get video"; float t = y + 104;
            if (!ask.wrong.empty()) wrapped(ask.wrong, in, t, iw, .9f); else if (fresh) { if (vpn) { text(SMALL, L"A VPN is on. YouTube often refuses VPNs.", in, t, .95f, iw, LEFT, 0); t += 24; } if (!toolsHere) text(SMALL, L"Needs yt-dlp, a free program. 68 MB to download, once.", in, t, .6f, iw, LEFT, 0); }
            else if (tube.step == 1) { wstring s; { std::lock_guard g(tube.look->lock); s = tube.look->line; } double d = tube.look->part; if (d >= 0) s += L"  " + std::to_wstring((int)(d * 100)) + L"%"; float k = (float)fmod(now, 1.4) / 1.4f; text(SMALL, s, in, t, .85f, iw, LEFT, 0); ink(1, .14f); fill(in, t + 28, iw, 4, 2); ink(1, .8f); if (d >= 0) fill(in, t + 28, std::max(4.f, iw * (float)d), 4, 2); else fill(in + (iw - 90) * (.5f - .5f * cosf(k * 6.2832f)), t + 28, 90, 4, 2); }
            else if (tube.step == 2) { auto &f = tube.f; if (f.film && f.song) alt = song ? L"Get video" : L"Get song"; float tx = in; if (auto p = pics.find(L"tube"); p != pics.end() && p->second.b) { p->second.used = now; picture(p->second, in, t, 76, 76, 8, 1, true); tx += 92; } float tw = iw - (tx - in); int n = (int)lround(f.seconds); wchar_t c[40]; if (n >= 3600) swprintf(c, 40, L"%d:%02d:%02d", n / 3600, n / 60 % 60, n % 60); else swprintf(c, 40, L"%d:%02d", n / 60, n % 60);
                text(MID, song ? f.title : f.full, tx, t - 1, 1, tw, LEFT, 0); text(SMALL, (f.artist.empty() ? L"" : f.artist + L"      ") + c, tx, t + 26, .8f, tw, LEFT, 0); wstring s; for (int k = 0; k < 2; k++) for (auto &e : all) if (e.kind == (k ? FILMS : SONGS) && (k == 0) == song && !_wcsicmp(e.name.c_str(), tubeName(k == 0).c_str())) s = L"Already on the card."; if (s.empty()) { if (f.song) s = L"Song " + sizeText(f.song); if (f.film) s += (s.empty() ? L"" : L"      ") + wstring(L"Video ") + sizeText(f.film); } text(SMALL, s, tx, t + 49, .55f, tw, LEFT, 0); } } break;
        case A_AGE: { text(SMALL, ask.note, in, y + 54, .85f, iw, LEFT, 0); text(SMALL, L"Others need the passcode.", in, y + 78, .55f, iw, LEFT, 0); static const wchar_t *t[] = { L"Everyone", L"Teen", L"Adult" }; float bx = x + w - 28; for (int i = 0; i < 3; i++) { bx -= 112; button(t[i], bx, by, 112, D_ALT, i, i == std::max(ask.plan.level, 0)); bx -= 10; } button(L"Cancel", bx - 86, by, 86, D_NO); } return;
        case A_CONSOLE: { text(SMALL, ask.note, in, y + 52, .85f, iw, LEFT, 0); float cw = (iw - 20) / 3; for (int i = 0; i < SYSTEMS; i++) button(systems[i].name, in + i % 3 * (cw + 10), y + 86 + i / 3 * 40, cw, D_ALT, i); button(L"Cancel", x + w - 28 - 90, by, 90, D_NO); } return;
        default: break; }
    float bw = 124, bx = x + w - 28 - bw; if ((isPool && pool.step == 1) || (isTube && tube.step == 1)) ink(1, .1f), fill(bx, by, bw, 32, 16), text(SMALL, yes, bx + bw / 2, by + 8, .4f, bw, CENTRE, 0); else button(yes, bx, by, bw, D_YES, 0, true); if (alt) { bx -= bw + 10; button(alt, bx, by, bw, D_ALT); } bx -= 100; bool offer = ask.what == A_UPDATE; if (!offer || newApp() || newConsole()) button(offer ? L"Later" : L"Cancel", bx, by, 90, D_NO);
}
static void drawAll()
{
    zones.clear(); float in = ease((float)(now - started - .25) * 2.6f);
    if (card.root.empty()) {
        float a = ease((float)now * 2), cy = VH / 2; icon(ejectState == 2 ? I_TICK : I_CARD, VW / 2 - 40, cy - 110, 80, a); int st = ejectState;
        if (ejected && st) { text(BIG, st == 1 ? L"Ejecting..." : st == 2 ? L"You can take the card out now." : L"The card was not ejected", VW / 2, cy - 6, a, VW - 40, CENTRE); wstring n; { std::lock_guard g(progress.lock); n = progress.line; } if (st == 3) text(MID, n, VW / 2, cy + 32, a * .7f, VW - 40, CENTRE); if (st == 3) button(L"Try again", VW / 2 - 60, cy + 72, 120, AGAIN, 0, true); }
        else { text(BIG, L"Put the SF3000's card in this PC", VW / 2, cy - 6, a, VW - 40, CENTRE); } return; }
    // the row of sections
    glide += ((float)at - glide) * (1 - expf(-(float)dt * 13)); float gap = std::min(132.f, (VW - 330) / ((int)SECTIONS - .4f)), x0 = 92 + (1 - in) * std::min(70.f, gap * .45f);
    for (int i = 0; i < SECTIONS; i++) { float nigh = std::clamp(1 - fabsf((float)i - glide), 0.f, 1.f), x = x0 + i * gap, s = 40 + 26 * nigh; bool h = isHot(GO, i); if (nigh > .2f) halo(x, 74, 84, nigh * in); icon(sectionIcon[i], x - s / 2, 74 - s / 2, s, in * (h ? .95f : .55f + .45f * nigh)); text(SMALL, sectionName[i], x, 116, in * (h ? .9f : .3f + .7f * nigh), gap, CENTRE); zone(x - gap / 2, 30, gap, 108, GO, i, sectionName[i]); }
    // search
    float sw = std::min(220.f, VW - x0 - ((int)SECTIONS - 1) * gap - gap / 2 - 30); if (at != CARDPAGE && sw > 90) { float x = VW - 40 - sw; bool h = isHot(SEARCH), on = finding || !find.empty(); ink(1, in * (on ? .22f : h ? .2f : .12f)); fill(x, 56, sw, 34, 17); icon(I_SEARCH, x + 10, 64, 18, in * .8f, 0); dc->PushAxisAlignedClip(box(x + 34, 56, sw - 62, 34), D2D1_ANTIALIAS_MODE_ALIASED); float tw = width(SMALL, find), off = std::max(0.f, tw - sw + 68); if (on) { text(SMALL, find, x + 36 - off, 65, in, 4000, LEFT, 0); if (finding && fmod(now, 1.0) < .55) { ink(1, in); dc->FillRectangle(box(x + 37 - off + tw, 64, 1.3f, 18), brush.Get()); } } else text(SMALL, L"Type to search", x + 36, 65, in * .55f, 4000, LEFT, 0); dc->PopAxisAlignedClip(); zone(x, 56, sw, 34, SEARCH, 0, L"Search"); if (!find.empty()) { text(MID, L"\u00d7", x + sw - 24, 63, in * .9f, 40, LEFT, 0); zone(x + sw - 32, 56, 32, 34, SEARCH_CLEAR, 0, L"Clear"); } }
    text(SMALL, sizeText(card.free) + L" free", VW - 40, 24, in * .6f, 300, RIGHT);
    // under it: a choice in the album, or how many
    float y = 170; if (at == ALBUM) { float x = 40; int n[4] = {}; for (auto &e : all) if (e.kind <= RECS) { n[0]++; n[e.kind + 1]++; } static const wchar_t *t[] = { L"All", L"Screenshots", L"Photos", L"Recordings" }; for (int i = 0; i < 4; i++) { wstring s = wstring(t[i]) + L"  " + std::to_wstring(n[i]); float w = width(SMALL, s) + 30; bool on = only == i - 1; if (in > .05f) { ink(1, in * (on ? .92f : isHot(ONLY, i - 1) ? .24f : .12f)); fill(x, y, w, 30, 15); if (on) { auto l = layout(SMALL, s, w); ink3(10, 14, 24, in); dc->DrawTextLayout({ x + 15, y + 7 }, l.Get(), brush.Get()); } else text(SMALL, s, x + 15, y + 7, in, 400, LEFT, 0); } zone(x, y, w, 30, ONLY, i - 1, t[i]); x += w + 10; } }
    else if (at != CARDPAGE) { static const wchar_t *t[] = { L"", L"song", L"film", L"book", L"game", L"BIOS file" }; text(MID, plural(std::count_if(shown.begin(), shown.end(), [](int i) { return !missing(all[i]); }), inGame.empty() ? t[at] : L"save"), 40, y + 5, in * .8f); if (at == GAMES && in > .05f) { if (!inGame.empty()) button(L"Back", VW - 40 - 92, y - 1, 92, LEAVE); else button(console < 0 ? L"All consoles" : systems[console].name, VW - 40 - 160, y - 1, 160, CONSOLE); } if ((at == BOOKS || at == MUSIC || at == MOVIES) && in > .05f) { bool e6 = at == BOOKS; float w = e6 ? 92.f : 112.f; text(SMALL, L"Source", VW - 40 - w - 12, y + 7, in * .6f, 200, RIGHT); button(e6 ? L"e621" : L"YouTube", VW - 40 - w, y - 1, w, SOURCE, 0, false, I_GLOBE); } }
    if (at == CARDPAGE) drawCard(in); else drawList(in);
    // the bottom line
    float by = VH - 29; if (at != CARDPAGE) { if (!chosen.empty()) { unsigned long long b = 0; for (auto &e : all) if (chosen.count(e.path)) b += e.size; text(SMALL, std::to_wstring(chosen.size()) + L" chosen, " + sizeText(b), 40, by, in * .9f); } text(SMALL, chosen.empty() ? L"Drop files to upload" : L"Right-click for more", VW - 40, by, in * .5f, VW - 260, RIGHT); }
    // copying, or news
    if (progress.busy || (planning && now - planFrom > .4)) {
        float w = std::min(460.f, VW - 40), x = (VW - w) / 2, y = VH - 112; ink3(10, 11, 16, .9f); fill(x, y, w, 72, 16); zone(x, y, w, 72, NOTHING); double d = (double)progress.done, t = std::max(1.0, (double)progress.total); wstring n = L"Looking through the files", u = L" "; if (progress.busy) { std::lock_guard g(progress.lock); n = progress.line; u = progress.under; } else d = 0;
        text(SMALL, n, x + 20, y + 14, 1, w - 120, LEFT, 0); text(SMALL, u.empty() ? sizeText(progress.done) + L" of " + sizeText(progress.total) : u, x + 20, y + 48, .6f, w - 120, LEFT, 0); ink(1, .2f); fill(x + 20, y + 37, w - 120, 6, 3); ink(1, 1); fill(x + 20, y + 37, std::max(6.f, (float)std::min(1., d / t) * (w - 120)), 6, 3); button(L"Stop", x + w - 84, y + 20, 68, STOP); }
    else if (toast.until > now) { float a = std::min(1.f, (float)(toast.until - now) * 3), w = std::min(560.f, VW - 40); auto l = layout(SMALL, toast.say, w - 64); l->SetWordWrapping(DWRITE_WORD_WRAPPING_WRAP); l->SetMaxHeight(200); DWRITE_TRIMMING no = {}; l->SetTrimming(&no, nullptr); DWRITE_TEXT_METRICS m; l->GetMetrics(&m); float h = m.height + 24, tw = std::min(w, m.width + 66), x = (VW - tw) / 2, y = VH - 44 - h; ink3(10, 11, 16, .92f * a); fill(x, y, tw, h, 16); icon(toast.bad ? I_INFO : I_TICK, x + 14, y + h / 2 - 10, 20, a, 0); ink(1, a); dc->DrawTextLayout({ x + 46, y + 12 }, l.Get(), brush.Get()); zone(x, y, tw, h, CLOSE_TOAST, 0, toast.say); }
    if (menu.on) { zone(0, 0, VW, VH, M_OUT); float w = 210, h = menu.it.size() * 34 + 12.f, x = std::min(menu.x, VW - w - 8), y = std::min(menu.y, VH - h - 8); ink3(10, 11, 16, .95f); fill(x, y, w, h, 12); ink(1, .16f); frame(x, y, w, h, 12, 1); for (int i = 0; i < (int)menu.it.size(); i++) { float iy = y + 6 + i * 34; if (isHot(M_ITEM, i)) { ink(1, .18f); fill(x + 6, iy, w - 12, 34, 8); } text(SMALL, menu.it[i].name, x + 20, iy + 9, 1, w - 30, LEFT, 0); if (menu.it[i].on) icon(I_TICK, x + w - 34, iy + 8, 18, 1, 0); zone(x + 6, iy, w - 12, 34, M_ITEM, i, menu.it[i].name); } }
    if (ask.what) drawAsk();
    if (dropping) { ink3(10, 11, 16, .72f); dc->FillRectangle(box(0, 0, VW, VH), brush.Get()); ink(1, .8f); frame(18, 18, VW - 36, VH - 36, 22, 2); icon(I_UPLOAD, VW / 2 - 36, VH / 2 - 80, 72, 1); text(BIG, !dropLink.empty() ? wstring([] { wstring w; return tubeAddress(dropLink, w); }() ? L"YouTube" : L"e621 pool") : dropCount ? L"Upload " + plural(dropCount, L"item") : wstring(L"Nothing here for the console"), VW / 2, VH / 2 + 10, 1, VW - 60, CENTRE); }
}
static wstring shotPath;
static void shoot()      // tests only: the finished picture as a file
{
    ComPtr<ID3D11Texture2D> t, c; if (FAILED(chain->GetBuffer(0, IID_PPV_ARGS(&t)))) return; D3D11_TEXTURE2D_DESC d; t->GetDesc(&d); d.Usage = D3D11_USAGE_STAGING; d.BindFlags = 0; d.CPUAccessFlags = D3D11_CPU_ACCESS_READ; d.MiscFlags = 0; if (FAILED(dev->CreateTexture2D(&d, nullptr, &c))) return; gpu->CopyResource(c.Get(), t.Get()); D3D11_MAPPED_SUBRESOURCE m; if (FAILED(gpu->Map(c.Get(), 0, D3D11_MAP_READ, 0, &m))) return;
    ComPtr<IWICStream> s; ComPtr<IWICBitmapEncoder> e; ComPtr<IWICBitmapFrameEncode> f; wic->CreateStream(&s); if (SUCCEEDED(s->InitializeFromFilename(shotPath.c_str(), GENERIC_WRITE))) { wic->CreateEncoder(GUID_ContainerFormatPng, nullptr, &e); e->Initialize(s.Get(), WICBitmapEncoderNoCache); e->CreateNewFrame(&f, nullptr); f->Initialize(nullptr); f->SetSize(d.Width, d.Height); WICPixelFormatGUID p = GUID_WICPixelFormat32bppBGR; f->SetPixelFormat(&p); if (p == GUID_WICPixelFormat32bppBGR) f->WritePixels(d.Height, m.RowPitch, m.RowPitch * d.Height, (BYTE *)m.pData); else { ComPtr<IWICBitmap> b; wic->CreateBitmapFromMemory(d.Width, d.Height, GUID_WICPixelFormat32bppBGR, m.RowPitch, m.RowPitch * d.Height, (BYTE *)m.pData, &b); ComPtr<IWICBitmapSource> q; WICConvertBitmapSource(p, b.Get(), &q); f->WriteSource(q.Get(), nullptr); } f->Commit(); e->Commit(); } gpu->Unmap(c.Get(), 0);
}
static bool render()
{
    RECT r; GetClientRect(win, &r); if (r.right < 8 || r.bottom < 8) return true; D2D1_SIZE_U had = target ? target->GetPixelSize() : D2D1::SizeU();
    if (had.width != (UINT)r.right || had.height != (UINT)r.bottom) { dc->SetTarget(nullptr); target = nullptr; view = nullptr; gpu->ClearState(); gpu->Flush(); if (FAILED(chain->ResizeBuffers(0, 0, 0, DXGI_FORMAT_UNKNOWN, 0)) || FAILED(targetOpen())) return false; }
    float dip = GetDpiForWindow(win) / 96.f, z = std::clamp(r.bottom / dip / 720, .85f, 1.5f); S = dip * z; VW = r.right / S; VH = r.bottom / S;
    wstring k; Thumb t; for (int i = 0; i < 6 && thumbTake(k, t); i++) { Pic p; p.used = now; if (t.w) { p.w = (float)t.w; p.h = (float)t.h; auto bp = D2D1::BitmapProperties1(D2D1_BITMAP_OPTIONS_NONE, D2D1::PixelFormat(DXGI_FORMAT_B8G8R8A8_UNORM, D2D1_ALPHA_MODE_PREMULTIPLIED)); dc->CreateBitmap(D2D1::SizeU(t.w, t.h), t.px.data(), t.w * 4, &bp, &p.b); } pics[k] = p; }
    if (pics.size() > 500) for (auto i = pics.begin(); i != pics.end(); ) if (now - i->second.used > 10) i = pics.erase(i); else ++i;
    float want = card.root.empty() ? .55f : 1; static float light = 0; light += (want - light) * (1 - expf(-(float)dt * 5)); for (int i = 0; i < 4; i++) for (int j = 0; j < 3; j++) { float to = theme->c[i][j] / 255.f; ramp[i][j] = now < .1 ? to : ramp[i][j] + (to - ramp[i][j]) * (1 - expf(-(float)dt * 6)); }
    struct { float size[2], sec, reach, light, pad[3]; float ramp[4][4]; } c = { { (float)r.right, (float)r.bottom }, (float)now, std::min(1.2f, (float)now * 1.1f), light }; memcpy(c.ramp, ramp, sizeof ramp); gpu->UpdateSubresource(cb.Get(), 0, nullptr, &c, 0, 0);
    D3D11_VIEWPORT v = { 0, 0, (float)r.right, (float)r.bottom, 0, 1 }; gpu->RSSetViewports(1, &v); gpu->OMSetRenderTargets(1, view.GetAddressOf(), nullptr); gpu->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST); gpu->VSSetShader(vs.Get(), nullptr, 0); gpu->PSSetShader(ps.Get(), nullptr, 0); gpu->PSSetConstantBuffers(0, 1, cb.GetAddressOf()); gpu->Draw(3, 0);
    dc->BeginDraw(); dc->SetTransform(D2D1::Matrix3x2F::Scale(S, S)); drawAll(); HRESULT h = dc->EndDraw(); live = zones; if (h == D2DERR_RECREATE_TARGET) return false; if (!shotPath.empty()) { shoot(); shotPath.clear(); } h = chain->Present(1, 0); return h != DXGI_ERROR_DEVICE_REMOVED && h != DXGI_ERROR_DEVICE_RESET;
}

// ---- files dragged in and out
struct DropIn : IDropTarget {
    ComPtr<IDropTargetHelper> help; vector<wstring> names; bool ours = false; DropIn() { CoCreateInstance(CLSID_DragDropHelper, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&help)); }
    STDMETHODIMP QueryInterface(REFIID i, void **p) override { if (i == IID_IUnknown || i == IID_IDropTarget) { *p = this; return S_OK; } *p = nullptr; return E_NOINTERFACE; } STDMETHODIMP_(ULONG) AddRef() override { return 2; } STDMETHODIMP_(ULONG) Release() override { return 1; }
    DWORD effect(DWORD can) { return dropping && dropCount && can & DROPEFFECT_COPY ? DROPEFFECT_COPY : DROPEFFECT_NONE; }      // only ever copy, so nothing is taken away from the PC
    STDMETHODIMP DragEnter(IDataObject *o, DWORD, POINTL p, DWORD *e) override
    {
        names.clear(); FORMATETC f = { CF_HDROP, nullptr, DVASPECT_CONTENT, -1, TYMED_HGLOBAL }; STGMEDIUM m; if (SUCCEEDED(o->GetData(&f, &m))) { auto d = (HDROP)m.hGlobal; UINT n = DragQueryFileW(d, ~0u, nullptr, 0); for (UINT i = 0; i < n; i++) { wstring s(DragQueryFileW(d, i, nullptr, 0), 0); DragQueryFileW(d, i, s.data(), (UINT)s.size() + 1); names.push_back(s); } ReleaseStgMedium(&m); }
        dropLink.clear(); if (names.empty()) { f.cfFormat = CF_UNICODETEXT; if (SUCCEEDED(o->GetData(&f, &m))) { if (auto p = (const wchar_t *)GlobalLock(m.hGlobal)) { wstring t(p, wcsnlen(p, std::min<size_t>(3000, GlobalSize(m.hGlobal) / 2))), host; int n; if (poolAddress(t, host, n) || tubeAddress(t, host)) dropLink = t; GlobalUnlock(m.hGlobal); } ReleaseStgMedium(&m); } }
        dropCount = dropLink.empty() ? 0 : 1; for (auto &s : names) { DWORD a = GetFileAttributesW(s.c_str()); if (a != INVALID_FILE_ATTRIBUTES && (a & FILE_ATTRIBUTE_DIRECTORY || kindOf(s) >= 0 || mayBeGame(s) || s.ends_with(L".srt"))) dropCount++; } dropping = !ours && !card.root.empty() && !ask.what && !(names.empty() && dropLink.empty()); menu.on = false; *e = effect(*e); POINT q = { p.x, p.y }; if (help) help->DragEnter(win, o, &q, *e); return S_OK;
    }
    STDMETHODIMP DragOver(DWORD, POINTL p, DWORD *e) override { *e = effect(*e); POINT q = { p.x, p.y }; if (help) help->DragOver(&q, *e); return S_OK; }
    STDMETHODIMP DragLeave() override { dropping = false; if (help) help->DragLeave(); return S_OK; }
    STDMETHODIMP Drop_(IDataObject *o, POINTL p, DWORD *e) { bool on = dropping; *e = effect(*e); dropping = false; POINT q = { p.x, p.y }; if (help) help->Drop(o, &q, *e); if (on) { wstring w; if (!dropLink.empty() && tubeAddress(dropLink, w)) askTube(dropLink); else if (!dropLink.empty()) askPool(dropLink); else upload(names); } return S_OK; }
    STDMETHODIMP Drop(IDataObject *o, DWORD, POINTL p, DWORD *e) override { return Drop_(o, p, e); }
}; static DropIn *drop;
struct Source : IDropSource { STDMETHODIMP QueryInterface(REFIID i, void **p) override { if (i == IID_IUnknown || i == IID_IDropSource) { *p = this; return S_OK; } *p = nullptr; return E_NOINTERFACE; } STDMETHODIMP_(ULONG) AddRef() override { return 2; } STDMETHODIMP_(ULONG) Release() override { return 1; } STDMETHODIMP QueryContinueDrag(BOOL esc, DWORD k) override { return esc ? DRAGDROP_S_CANCEL : k & MK_LBUTTON ? S_OK : DRAGDROP_S_DROP; } STDMETHODIMP GiveFeedback(DWORD) override { return DRAGDROP_S_USEDEFAULTCURSORS; } };
static ComPtr<IDataObject> dataOf(const vector<wstring> &v) { vector<LPITEMIDLIST> l; for (auto &s : v) if (auto i = ILCreateFromPathW(s.c_str())) l.push_back(i); ComPtr<IDataObject> o; ComPtr<IShellItemArray> a; if (!l.empty() && SUCCEEDED(SHCreateShellItemArrayFromIDLists((UINT)l.size(), (LPCITEMIDLIST *)l.data(), &a))) a->BindToHandler(nullptr, BHID_DataObject, IID_PPV_ARGS(&o)); for (auto i : l) ILFree(i); return o; }
static void dragOut() { auto o = dataOf(chosenFiles()); if (!o) return; static Source s; DWORD e; drop->ours = true; ReleaseCapture(); DoDragDrop(o.Get(), &s, DROPEFFECT_COPY, &e); drop->ours = false; mouse.down = false; }

// ---- mouse and keys
static int mods = -1; static bool ctrlKey() { return mods >= 0 ? mods & 1 : GetKeyState(VK_CONTROL) < 0; } static bool shiftKey() { return mods >= 0 ? mods & 2 : GetKeyState(VK_SHIFT) < 0; }
static int hit(float x, float y) { for (int i = (int)live.size() - 1; i >= 0; i--) { auto &z = live[i]; if (x >= z.x && x < z.x + z.w && y >= z.y && y < z.y + z.h) return i; } return -1; }
static void choose(int n, bool ctrl, bool shift)
{
    if (n < 0 || n >= (int)shown.size()) return; if (missing(all[shown[n]])) { chosen.clear(); if (focus != n) play(S_MOVE); focus = anchor = n; return; } auto &p = all[shown[n]].path; if (shift && anchor >= 0) { if (!ctrl) chosen.clear(); for (int i = std::min(anchor, n); i <= std::max(anchor, n); i++) if (!missing(all[shown[i]])) chosen.insert(all[shown[i]].path); } else { if (ctrl) { if (!chosen.erase(p)) chosen.insert(p); } else { chosen.clear(); chosen.insert(p); } anchor = n; } if (focus != n || ctrl) play(S_MOVE); focus = n;
}
static void barTo(float y) { float h = std::max(36.f, viewH * viewH / contentH); if (contentH > viewH) scroll[at].to = scroll[at].now = std::clamp((y - mouse.bar - TOP) / (viewH - h), 0.f, 1.f) * (contentH - viewH); }
static void press(float x, float y, bool twice)
{
    int i = hit(x, y); mouse.down = true; mouse.dragged = false; mouse.dx = x; mouse.dy = y; mouse.on = -1; Zone z = i >= 0 ? live[i] : Zone{ 0, 0, 0, 0, NOTHING, 0 }; if (z.act != SEARCH) finding = false; bool c = ctrlKey(), s = shiftKey();
    switch (z.act) {
        case ITEM: if (!twice || c || s) { bool had = z.n < (int)shown.size() && chosen.count(all[shown[z.n]].path); if (had && !c && !s) mouse.on = z.n; else choose(z.n, c, s); } else { choose(z.n, false, false); open(); } break;
        case BAR: { float h = std::max(36.f, viewH * viewH / contentH), t = TOP + (viewH - h) * scroll[at].now / std::max(1.f, contentH - viewH); mouse.bar = y >= t && y < t + h ? y - t : h / 2; barTo(y); } break;
        case NOTHING: if (i < 0 && !chosen.empty()) { chosen.clear(); focus = -1; } break; case M_OUT: menu.on = false; break; default: mouse.on = i; }
}
static void release(float x, float y)
{
    int i = hit(x, y); bool was = mouse.down; mouse.down = false; if (mouse.bar >= 0) { mouse.bar = -1; return; } if (!was || mouse.dragged) return; if (i < 0) return; Zone z = live[i];
    if (z.act == ITEM) { if (mouse.on == z.n && mouse.on >= 0) choose(z.n, false, false); return; } if (mouse.on != i) return;
    switch (z.act) { case GO: go(z.n); break; case ONLY: if (only != z.n) { only = z.n; chosen.clear(); focus = -1; changed = now; scroll[ALBUM] = {}; filter(); play(S_SLIDE); } break; case SEARCH: finding = true; break; case SEARCH_CLEAR: find.clear(); finding = false; filter(); play(S_BACK); break; case SOURCE: if (at == BOOKS) askPool(L""); else askTube(L""); break; case D_ALT: other(z.n); break; case D_SMALL: ask.fit = !ask.fit; play(S_MOVE); break; case STOP: progress.cancel = true; play(S_BACK); break; case CLOSE_TOAST: toast.until = 0; break; case M_ITEM: { int a = menu.it[z.n].act; menu.on = false; doAct(a); } break; case D_YES: answer(true); break; case D_NO: answer(false); break; case D_FIELD: ask.all = false; break; case AGAIN: ejectBegin(); break; default: doAct(z.act); }
}
static void rightClick(float x, float y)
{
    int i = hit(x, y); if (ask.what || card.root.empty()) return; menu.on = false; if (i >= 0 && live[i].act == M_OUT) { return; } menu.it.clear(); menu.x = x; menu.y = y;
    if (i >= 0 && live[i].act == ITEM) { int n = live[i].n; if (n < (int)shown.size() && !chosen.count(all[shown[n]].path)) choose(n, false, false);
        if (at == GAMES || at == BIOSES) { auto e = one(); if (e && e->kind == GAME) menu.it.push_back({ L"See its saves", OPEN }); menu.it.push_back({ L"Save a copy on this PC...", SAVE }); if (e) menu.it.push_back({ L"Show in its folder", REVEAL }); if (!e || !e->fixed) menu.it.push_back({ L"Delete", REMOVE }); menu.on = true; play(S_OPEN); return; }
        menu.it = { { L"Open", OPEN }, { L"Save a copy on this PC...", SAVE } }; if (chosen.size() == 1) { menu.it.push_back({ L"Rename", RENAME }); menu.it.push_back({ L"Show in its folder", REVEAL }); } if (at == ALBUM && std::count_if(shown.begin(), shown.end(), [](int i) { return all[i].kind != RECS && chosen.count(all[i].path); }) > 1) menu.it.push_back({ L"Make a comic of these...", TO_COMIC });
        if (at == MUSIC || at == MOVIES || at == BOOKS) menu.it.push_back({ L"Make smaller...", SMALLER });
        if (at == MUSIC) { menu.it.push_back({ L"Set a picture...", COVER }); if (std::any_of(shown.begin(), shown.end(), [](int i) { return chosen.count(all[i].path) && !all[i].with.empty(); })) menu.it.push_back({ L"Remove its picture", UNCOVER }); }
        if (card.flags) { static const wchar_t *t[] = { L"Mark for everyone", L"Mark as Teen", L"Mark as Adult" }; for (int k = 0; k < 3; k++) menu.it.push_back({ t[k], MARK + k, std::all_of(shown.begin(), shown.end(), [k](int i) { return !chosen.count(all[i].path) || std::max(all[i].level, 0) == k; }) }); } menu.it.push_back({ L"Delete", REMOVE }); }
    else if (at != CARDPAGE) { menu.it = { { L"Upload...", UPLOAD } }; if (at == BOOKS) menu.it.push_back({ L"Comic from e621...", SOURCE }); if (at == MUSIC || at == MOVIES) menu.it.push_back({ at == MUSIC ? L"Song from YouTube..." : L"Video from YouTube...", SOURCE }); if (!shown.empty()) menu.it.push_back({ L"Choose all", SELECT_ALL }); } menu.on = !menu.it.empty(); if (menu.on) play(S_OPEN);
}
static void step(int by) { if (shown.empty()) return; int n = focus < 0 ? 0 : std::clamp(focus + by, 0, (int)shown.size() - 1); choose(n, false, shiftKey()); keyed = true; }
static void key(WPARAM k)
{
    bool c = ctrlKey(); if (card.root.empty()) { if (k == VK_RETURN && ejectState == 3) ejectBegin(); return; }
    if (ask.what) { if (k == VK_ESCAPE) answer(false); else if (k == VK_RETURN) answer(true); else if (asksText() && c && k == 'A') ask.all = true; else if (asksText() && (k == VK_LEFT || k == VK_RIGHT || k == VK_END || k == VK_HOME)) ask.all = false; else if (asksText() && k == VK_DELETE && ask.all) { ask.text.clear(); ask.all = false; lookStop(); } return; }
    if (menu.on) { if (k == VK_ESCAPE) menu.on = false; return; } int cols = at == CARDPAGE ? 1 : shape().cols;
    if (c) { switch (k) { case VK_LEFT: go(at - 1); break; case VK_RIGHT: go(at + 1); break; case 'O': if (at != CARDPAGE) doAct(UPLOAD); break; case 'V': paste(); break; case 'A': doAct(SELECT_ALL); break; case 'S': save(); break; case 'F': finding = at != CARDPAGE; break; } return; }
    switch (k) {
        case VK_TAB: { int n = (at + (shiftKey() ? SECTIONS - 1 : 1)) % SECTIONS; go(n); } break; case VK_LEFT: if (at == CARDPAGE || focus <= 0) go(at - 1); else step(-1); break; case VK_RIGHT: if (at == CARDPAGE || shown.empty()) go(at + 1); else step(1); break; case VK_UP: step(-cols); break; case VK_DOWN: step(cols); break;
        case VK_HOME: step(-1000000); break; case VK_END: step(1000000); break; case VK_PRIOR: step(-cols * 3); break; case VK_NEXT: step(cols * 3); break; case VK_RETURN: open(); break; case VK_DELETE: askDelete(); break; case VK_F2: askRename(); break; case VK_F5: look(); findNow(); break;
        case VK_ESCAPE: if (!find.empty() || finding) { find.clear(); finding = false; filter(); } else if (!inGame.empty() && chosen.empty()) leaveGame(); else { chosen.clear(); focus = -1; } break; }
}
static void letter(wchar_t c)
{
    if (ctrlKey() && !(GetKeyState(VK_MENU) < 0)) { if (c == 22 && asksText() && OpenClipboard(win)) { if (auto h = GetClipboardData(CF_UNICODETEXT)) { if (auto p = (const wchar_t *)GlobalLock(h)) { if (ask.all) ask.text.clear(); ask.all = false; lookStop(); ask.wrong.clear(); for (; *p >= 32 && ask.text.size() < 300; p++) ask.text += *p; pinOnly(); GlobalUnlock(h); } } CloseClipboard(); } return; }
    auto edit = [&](wstring &s, bool wipe) { if (c == 8) { if (wipe) s.clear(); else if (!s.empty()) { bool pair = IS_LOW_SURROGATE(s.back()); s.pop_back(); if (pair && !s.empty()) s.pop_back(); } } else if (c >= 32 && c != 127) { if (wipe) s.clear(); if (s.size() < 300) s += c; } else return false; return true; };
    if (asksText()) { if (edit(ask.text, ask.all)) { pinOnly(); ask.all = false; ask.wrong.clear(); lookStop(); } return; } if (ask.what || menu.on || at == CARDPAGE || card.root.empty()) return;
    if (c == L' ' && find.empty() && !finding) return; if (edit(find, false)) { finding = !find.empty() || c != 8; scroll[at] = {}; filter(); focus = -1; chosen.clear(); }
}
static wstring quote(const wstring &s) { wstring o = L"\""; for (wchar_t c : s) { if (c == L'"' || c == L'\\') o += L'\\'; if (c >= 32) o += c; } return o + L"\""; }
static void testCommand(const wstring &s)      // only with --test: lets the test program see and steer without the real mouse
{
    size_t p = s.find(L' '); wstring c = s.substr(0, p), a = p == wstring::npos ? L"" : s.substr(p + 1); if (c == L"shot") shotPath = a; else if (c == L"mods") mods = _wtoi(a.c_str());
    else if (c == L"drop") { vector<wstring> v; size_t i = 0; while (i <= a.size()) { size_t e = a.find(L'|', i); if (e == wstring::npos) e = a.size(); v.push_back(a.substr(i, e - i)); i = e + 1; } auto o = dataOf(v); if (!o) return tell(L"TEST: no data object", true); DWORD e = DROPEFFECT_COPY | DROPEFFECT_MOVE; POINTL q = {}; drop->DragEnter(o.Get(), 0, q, &e); e = 7; drop->DragOver(0, q, &e); e = 7; drop->Drop(o.Get(), 0, q, &e); if (e != DROPEFFECT_COPY && e != DROPEFFECT_NONE) tell(L"TEST: wrong drop effect", true); }
    else if (c == L"hover") { vector<wstring> v = { a }; auto o = dataOf(v); DWORD e = 7; POINTL q = {}; if (a.empty()) drop->DragLeave(); else drop->DragEnter(o.Get(), 0, q, &e); } else if (c == L"backupto") backupTo = a; else if (c == L"picture") testPicture = a; else if (c == L"link") { wstring w; if (tubeAddress(a, w)) askTube(a); else askPool(a); } else if (c == L"vpn") testVpn = _wtoi(a.c_str()); else if (c == L"every") SetTimer(win, 1, _wtoi(a.c_str()), nullptr); else if (c == L"slow") progress.slow = _wtoi(a.c_str()); else if (c == L"look") { look(); findNow(); }
    else if (c == L"state") { wstring o = L"{\"section\":" + std::to_wstring(at) + L",\"busy\":" + (progress.busy || scanning || planning || pool.step == 1 || tube.step == 1 ? L"true" : L"false") + L",\"toast\":" + quote(toast.until > now ? toast.say : L"") + L",\"find\":" + quote(find) + L",\"ask\":" + std::to_wstring(ask.what) + L",\"wrong\":" + quote(ask.wrong) + L",\"title\":" + quote(ask.title) + L",\"game\":" + quote(theGame() ? theGame()->name : L"") + L",\"gameBytes\":" + std::to_wstring(gameBytes) + L",\"about\":" + quote([] { wstring o; for (int i : shown) o += all[i].folder + L"/" + (missing(all[i]) ? L"-" : all[i].ext) + L"/" + std::to_wstring(all[i].saves) + L"/" + std::to_wstring(all[i].size) + L"|"; return o; }()) + L",\"note\":" + quote(ask.note) + L",\"clock\":" + quote(clockSaid) + L",\"news\":" + quote(newsTitle()) + L",\"newsStep\":" + std::to_wstring(newsStep) + L",\"build\":" + std::to_wstring(haveBuild) + L",\"app\":\"" APP_VERSION "\"" + L",\"text\":" + quote(ask.text) + L",\"pool\":" + quote(pool.step == 2 ? pool.f.title + L" | " + std::to_wstring(pool.f.pages) + L" | " + ratingText(pool.f) + L" | " + std::to_wstring(pool.f.left) : L"") + L",\"tube\":" + quote(tube.step == 2 ? tube.f.artist + L" | " + tube.f.title + L" | " + std::to_wstring((int)tube.f.seconds) + L" | " + std::to_wstring(tube.f.song) + L" | " + std::to_wstring(tube.f.film) + L" | " + std::to_wstring(tube.f.h) + L" | " + std::to_wstring(tube.f.cover.size()) : tube.step ? L"looking" : L"") + L",\"vpn\":" + (vpnOn() ? L"true" : L"false") + L",\"card\":" + quote(card.root) + L",\"theme\":" + quote(theme->name) + L",\"pics\":" + std::to_wstring(std::count_if(pics.begin(), pics.end(), [](auto &x) { return x.second.b; })) + L",\"frame\":" + std::to_wstring(dt) + L",\"names\":["; for (size_t i = 0; i < shown.size(); i++) o += (i ? L"," : L"") + quote(all[shown[i]].name); o += L"],\"levels\":["; for (size_t i = 0; i < shown.size(); i++) o += (i ? L"," : L"") + std::to_wstring(all[shown[i]].level); o += L"],\"ticks\":["; for (size_t i = 0; menu.on && i < menu.it.size(); i++) o += (i ? L"," : L"") + std::to_wstring(menu.it[i].on); o += L"],\"chosen\":["; bool f = true; for (int i : shown) if (chosen.count(all[i].path)) { o += (f ? L"" : L",") + quote(all[i].name); f = false; } o += L"],\"zones\":["; for (size_t i = 0; i < live.size(); i++) { auto &z = live[i]; o += (i ? L",[" : L"[") + std::to_wstring(z.act) + L"," + std::to_wstring(z.n) + L"," + quote(z.name) + L"," + std::to_wstring((int)((z.x + z.w / 2) * S)) + L"," + std::to_wstring((int)((z.y + z.h / 2) * S)) + L"]"; } o += L"]}";
        int n = WideCharToMultiByte(CP_UTF8, 0, o.c_str(), (int)o.size(), nullptr, 0, nullptr, nullptr); std::string u(n, 0); WideCharToMultiByte(CP_UTF8, 0, o.c_str(), (int)o.size(), u.data(), n, nullptr, nullptr); HANDLE h = CreateFileW((a + L".new").c_str(), GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS, 0, nullptr); DWORD w; WriteFile(h, u.data(), n, &w, nullptr); CloseHandle(h); MoveFileExW((a + L".new").c_str(), a.c_str(), MOVEFILE_REPLACE_EXISTING); }
}
static LRESULT CALLBACK proc(HWND h, UINT m, WPARAM w, LPARAM l)
{
    float x = GET_X_LPARAM(l) / S, y = GET_Y_LPARAM(l) / S;
    switch (m) {
        case WM_MOUSEMOVE: { mouse.x = x; mouse.y = y; TRACKMOUSEEVENT t = { sizeof t, TME_LEAVE, h }; TrackMouseEvent(&t); if (mouse.bar >= 0) barTo(y); else if (mouse.down && !mouse.dragged && fabsf(x - mouse.dx) + fabsf(y - mouse.dy) > 8) { mouse.dragged = true; int i = hit(mouse.dx, mouse.dy); if (i >= 0 && live[i].act == ITEM && !chosen.empty() && !testing) dragOut(); } return 0; }
        case WM_MOUSELEAVE: mouse.x = mouse.y = -1; return 0;
        case WM_LBUTTONDOWN: case WM_LBUTTONDBLCLK: SetCapture(h); mouse.x = x; mouse.y = y; press(x, y, m == WM_LBUTTONDBLCLK); return 0;
        case WM_LBUTTONUP: release(x, y); ReleaseCapture(); return 0; case WM_CAPTURECHANGED: mouse.bar = -1; return 0;
        case WM_RBUTTONUP: rightClick(x, y); return 0; case WM_XBUTTONUP: if (GET_XBUTTON_WPARAM(w) == XBUTTON1 && !inGame.empty() && !ask.what) { leaveGame(); return TRUE; } go(at + (GET_XBUTTON_WPARAM(w) == XBUTTON1 ? -1 : 1)); return TRUE;
        case WM_MOUSEWHEEL: { POINT p = { GET_X_LPARAM(l), GET_Y_LPARAM(l) }; ScreenToClient(h, &p); float d = GET_WHEEL_DELTA_WPARAM(w) / 120.f; if (ask.what || menu.on || card.root.empty()) return 0; static float over; if (p.y / S < 140) { over += d; if (fabsf(over) >= 1) { go(at + (over < 0 ? 1 : -1)); over = 0; } } else scroll[at].to -= d * 110; return 0; }
        case WM_KEYDOWN: key(w); return 0; case WM_CHAR: letter((wchar_t)w); return 0;
        case MSG_SCAN: { auto n = (vector<Entry> *)l; scanning = false; if (!card.root.empty() && (n->empty() || n->front().path.starts_with(card.root))) { all.swap(*n); filter(); } delete n; return 0; }
        case MSG_PLAN: { auto p = (Plan *)l; planning = false; if (progress.cancel) tell(L"Stopped."); else planned(*p); delete p; return 0; }
        case MSG_POOL: { auto f = (PoolFacts *)l; if ((int)w == pool.turn && ask.what == A_POOL) { pool.cancel = nullptr; if (f->error.empty()) { pool.f = *f; pool.step = 2; play(S_OPEN); } else { pool.step = 0; ask.wrong = f->error; ask.wrong[0] = towupper(ask.wrong[0]); if (ask.wrong.back() != L'.') ask.wrong += L"."; play(S_BACK); } } delete f; return 0; }
        case MSG_TUBE: tubeCome((int)w, (TubeFacts *)l); return 0;
        case MSG_SLIM: slimCome((Slim *)l); return 0;
        case MSG_CLEAN: cleanCome((Clutter *)l); return 0;
        case MSG_NEWS: newsCome((Update *)l); return 0; case MSG_NEWAPP: { auto f = (wstring *)l; newAppStart(*f); delete f; return 0; }
        case MSG_CLOCK: { auto s = (wstring *)l; SYSTEMTIME t; GetLocalTime(&t); wchar_t b[120]; clockOk = s->empty(); if (clockOk) { swprintf(b, 120, L"Console clock set at %02d:%02d:%02d", t.wHour, t.wMinute, t.wSecond); clockSaid = b; } else clockSaid = L"Console clock not set: " + *s + L"."; delete s; return 0; }
        case WM_TIMER: clockTick(); return 0;
        case WM_DEVICECHANGE: findNow(); return TRUE; case WM_ACTIVATE: if (LOWORD(w) != WA_INACTIVE && !card.root.empty() && !progress.busy) { findNow(); look(); } return 0;
        case WM_COPYDATA: if (testing) { auto c = (COPYDATASTRUCT *)l; testCommand(wstring((const wchar_t *)c->lpData, c->cbData / 2)); return TRUE; } break;
        case WM_GETMINMAXINFO: { float d = GetDpiForWindow(h) / 96.f; ((MINMAXINFO *)l)->ptMinTrackSize = { (LONG)(640 * d), (LONG)(480 * d) }; return 0; }
        case WM_DPICHANGED: { auto r = (RECT *)l; SetWindowPos(h, nullptr, r->left, r->top, r->right - r->left, r->bottom - r->top, SWP_NOZORDER | SWP_NOACTIVATE); return 0; }
        case WM_ERASEBKGND: return 1; case WM_PAINT: ValidateRect(h, nullptr); return 0;
        case WM_SETCURSOR: if (LOWORD(l) == HTCLIENT) { int a = hot >= 0 && hot < (int)live.size() ? live[hot].act : NOTHING; SetCursor(LoadCursorW(nullptr, a == SEARCH || a == D_FIELD ? IDC_IBEAM : a == NOTHING || a == M_OUT || a == BAR || a == ITEM ? IDC_ARROW : IDC_HAND)); return TRUE; } break;
        case WM_CLOSE: if (progress.busy && !testing && MessageBoxW(h, L"Files are still being made or copied. Stop and close?", L"SF3001", MB_YESNO | MB_ICONQUESTION | MB_DEFBUTTON2) != IDYES) return 0; break;
        case WM_DESTROY: RevokeDragDrop(h); PostQuitMessage(0); return 0; }
    return DefWindowProcW(h, m, w, l);
}
int WINAPI wWinMain(HINSTANCE inst, HINSTANCE, PWSTR, int show)
{
    int n; wchar_t **a = CommandLineToArgvW(GetCommandLineW(), &n); DWORD after = 0; wstring replace; int sizeW = 0, sizeH = 0; wstring site, tubeSite, tools; for (int i = 1; i < n; i++) { wstring s = a[i]; if (s == L"--card" && i + 1 < n) wantedCard = a[++i]; else if (s == L"--test") testing = folderCards = true; else if (s == L"--site" && i + 1 < n) site = a[++i]; else if (s == L"--tube" && i + 2 < n) { tubeSite = a[++i]; tools = a[++i]; } else if (s == L"--updates" && i + 1 < n) updateSite = a[++i]; else if (s == L"--replace" && i + 1 < n) replace = a[++i]; else if (s == L"--go-on") goOn = true; else if (s == L"--eject" && i + 1 < n) ejectRoot = wstring(a[++i]).substr(0, 2) + L"\\"; else if (s == L"--after" && i + 1 < n) after = _wtoi(a[++i]); else if (s == L"--size" && i + 2 < n) { sizeW = _wtoi(a[++i]); sizeH = _wtoi(a[++i]); } }
    wchar_t temp[MAX_PATH]; GetTempPathW(MAX_PATH, temp); SetCurrentDirectoryW(temp);      // do not sit on the card
    if (testing) selfArgs = L" --test --updates " + updateSite + L" --card \"" + wantedCard + L"\""; else updateSite.clear();
    if (testing) testSite = site, testTube = tubeSite, testTools = tools, testVpn = tubeSite.empty() ? -1 : 0;      // never anywhere else than e621 and e926 otherwise
    if (after) if (HANDLE p = OpenProcess(SYNCHRONIZE, FALSE, after)) { WaitForSingleObject(p, 15000); CloseHandle(p); }
    if (!replace.empty())      // this is the new program, still on the PC
    {
        wstring why = replaceApp(replace), cmd = L"\"" + replace + L"\"" + (why.empty() ? L" --go-on" : L"") + L" --after " + std::to_wstring(GetCurrentProcessId()) + selfArgs; if (!why.empty() && !testing) MessageBoxW(nullptr, (L"The app was not updated: " + why + L".").c_str(), L"SF3001", MB_ICONWARNING);
        STARTUPINFOW si = { sizeof si }; PROCESS_INFORMATION pi; if (CreateProcessW(replace.c_str(), cmd.data(), nullptr, nullptr, FALSE, 0, nullptr, nullptr, &si, &pi)) { AllowSetForegroundWindow(pi.dwProcessId); CloseHandle(pi.hThread); CloseHandle(pi.hProcess); } return 0;
    }
    if (!testing) { CreateMutexW(nullptr, FALSE, L"SF3001 for Windows"); if (GetLastError() == ERROR_ALREADY_EXISTS && ejectRoot.empty()) { if (HWND w = FindWindowW(L"SF3001", nullptr)) { if (IsIconic(w)) ShowWindow(w, SW_RESTORE); SetForegroundWindow(w); return 0; } } if (ejectRoot.empty()) { std::error_code e; for (std::filesystem::directory_iterator i(wstring(temp) + L"SF3001", e), end; !e && i != end; i.increment(e)) if (i->path().filename().wstring().starts_with(L"work-") || i->path().filename().wstring().starts_with(L"SF3001_new")) { std::error_code q; std::filesystem::remove_all(i->path(), q); } } }      // left by a copy that was cut off
    if (FAILED(OleInitialize(nullptr))) return 1; WNDCLASSEXW c = { sizeof c, CS_DBLCLKS, proc, 0, 0, inst, LoadIconW(inst, MAKEINTRESOURCEW(1)), nullptr, nullptr, nullptr, testing ? L"SF3001 test" : L"SF3001" }; RegisterClassExW(&c);
    float d = GetDpiForSystem() / 96.f; int w = (int)((sizeW ? sizeW : 1120) * d), hh = (int)((sizeH ? sizeH : 740) * d); win = CreateWindowExW(testing ? WS_EX_TOOLWINDOW | WS_EX_NOACTIVATE : 0, c.lpszClassName, L"SF3001", testing ? WS_POPUP : WS_OVERLAPPEDWINDOW, testing ? -6000 : CW_USEDEFAULT, testing ? 0 : CW_USEDEFAULT, w, hh, nullptr, nullptr, inst, nullptr);
    BOOL dark = TRUE; if (HMODULE m = LoadLibraryExW(L"dwmapi.dll", nullptr, LOAD_LIBRARY_SEARCH_SYSTEM32)) if (auto f = (HRESULT(WINAPI *)(HWND, DWORD, LPCVOID, DWORD))GetProcAddress(m, "DwmSetWindowAttribute")) f(win, 20, &dark, sizeof dark);
    if (FAILED(CoCreateInstance(CLSID_WICImagingFactory, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&wic))) || FAILED(D2D1CreateFactory(D2D1_FACTORY_TYPE_SINGLE_THREADED, __uuidof(ID2D1Factory1), nullptr, (void **)d2.GetAddressOf())) || FAILED(fontsOpen()) || FAILED(screenOpen())) { MessageBoxW(win, L"This PC's graphics could not be started.", L"SF3001", MB_ICONERROR); return 1; }
    soundOpen(); thumbsStart(win, MSG_THUMB); drop = new DropIn; RegisterDragDrop(win, drop); if (!ejectRoot.empty()) ejectBegin(); else { SetTimer(win, 1, 30000, nullptr); findNow(); } ShowWindow(win, testing ? SW_SHOWNOACTIVATE : show);
    double last = clockNow(), checked = last, stir = last; float lx = 0, ly = 0; MSG m; bool run = true;
    while (run) {
        while (PeekMessageW(&m, nullptr, 0, 0, PM_REMOVE)) { if (m.message == WM_QUIT) run = false; if (m.message >= WM_KEYFIRST && m.message <= WM_MOUSELAST) stir = clockNow(); TranslateMessage(&m); DispatchMessageW(&m); } if (!run) break;
        now = clockNow(); dt = std::min(.1, now - last); last = now; if (mouse.x != lx || mouse.y != ly) { lx = mouse.x; ly = mouse.y; stir = now; }
        if (ejectState == 2 && ejected && !cardThere(ejectRoot)) ejectNote.clear();      // gone: from now on a card put in again is opened
        if (now - checked > 1.5) { checked = now; findNow(); }
        if (newsOffer && !card.root.empty() && ask.what == A_NONE && !menu.on && !progress.busy && !planning && now - started > 1) { if (newApp() || (newConsole() && news.build != skippedBuild(card.root))) askUpdate(); else newsOffer = false; }
        if (progress.finished) { wstring r; bool bad; { std::lock_guard g(progress.lock); r = progress.result; bad = progress.bad; progress.finished = false; } if (!card.root.empty()) { tell(r, bad); look(); findNow(); } play(bad ? S_BACK : S_OPEN); }
        hot = mouse.x < 0 || mouse.dragged ? -1 : hit(mouse.x, mouse.y); if (IsIconic(win)) { MsgWaitForMultipleObjects(0, nullptr, FALSE, 500, QS_ALLINPUT); continue; }
        if (!render() && FAILED(screenOpen())) { Sleep(500); continue; }
        bool lively = now - stir < 1 || now < 3 || now - changed < 1 || progress.busy || planning || pool.step == 1 || tube.step == 1 || testing || dropping; if (!lively) MsgWaitForMultipleObjects(0, nullptr, FALSE, GetForegroundWindow() == win ? 24 : 90, QS_ALLINPUT);      // calm: fewer pictures, less work
    }
    progress.cancel = true; poolStop(); tubeStop(); for (int i = 0; i < 400 && (progress.busy || (clockBusy && i < 100)); i++) Sleep(20); thumbsStop(); if (snd.x) { snd.x->StopEngine(); snd.x.Reset(); }
    ExitProcess(0);      // everything is saved and the workers have ended: Windows clears the rest away
}
