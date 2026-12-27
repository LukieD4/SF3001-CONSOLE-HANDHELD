/* sound.c : a store of ready sound between the decoder and the sound thread, a rate converter, and the decoders */
#include <libavcodec/avcodec.h>
#include <libavformat/avformat.h>
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wall"
#pragma GCC diagnostic ignored "-Wextra"
#define DR_MP3_IMPLEMENTATION
#define DR_MP3_NO_STDIO
#include "third/dr_mp3.h"
#define DR_FLAC_IMPLEMENTATION
#define DR_FLAC_NO_STDIO
#define DR_FLAC_NO_OGG
#include "third/dr_flac.h"
#include "third/stb_vorbis.h"
#pragma GCC diagnostic pop

/* ---- the store: 2.7 seconds at 48000 Hz. The decoder puts, the sound thread takes */
#define STORE (128 << 10)
#define KEEP 8192      /* already played, kept for the dancing bars */
static int16_t (*store)[2]; static volatile unsigned st_in, st_out; static volatile int st_hold = 1, st_quit; static volatile unsigned st_heard;      /* samples taken since the last flush */
static int store_feed(int16_t (*to)[2], int n)
{
   static int gain; unsigned have = st_in - st_out, i, at = st_out; __sync_synchronize();
   if (st_hold && !gain) return 0;
   if ((int)have < n) n = have;
   for (i = 0; i < (unsigned)n; i++, at++)      /* fades over a hundredth of a second, so that stopping does not click */
   {
      const int16_t *s = store[at & (STORE - 1)]; if (st_hold) gain = gain > 2 ? gain - 2 : 0; else if (gain < 1024) gain += 2;
      to[i][0] = s[0] * gain >> 10; to[i][1] = s[1] * gain >> 10;
   }
   if (!n && st_hold) gain = 0;
   st_heard += n; __sync_synchronize(); st_out = at; return n > 0;
}
static int store_open(void) { if (!store && !(store = calloc(STORE, 4))) return 0; st_in = st_out = st_heard = 0; st_hold = 1; snd_ahead = 240; snd_feed = store_feed; return 1; }
static sf_music_t *into;      /* the background player: straight into the shared memory, where it has made sure of room */
static void store_put(const int16_t (*s)[2], int n)
{
   if (into) { uint32_t at = into->in; for (; n > 0; n--, s++, at++) { int16_t *d = into->s[at & (SF_MUSIC_RING - 1)]; d[0] = s[0][0]; d[1] = s[0][1]; } __sync_synchronize(); into->in = at; return; }
   while (n > 0 && !st_quit && !stop) { int room = STORE - KEEP - (int)(st_in - st_out), k = n < room ? n : room, i; if (k < 256 && k < n) { usleep(8000); continue; } for (i = 0; i < k; i++) { int16_t *d = store[(st_in + i) & (STORE - 1)]; d[0] = s[i][0]; d[1] = s[i][1]; } __sync_synchronize(); st_in += k; s += k; n -= k; }
}
/* ---- rate converter: 32 points around each new sample, 256 positions between two old ones */
#define TAPS 32
typedef struct { int rate, n; uint64_t at, step; int16_t tab[257][TAPS]; int16_t b[4096 + TAPS][2]; } conv_t;
static void conv_open(conv_t *c, int rate)
{
   int p, k; float cut = rate > 48000 ? 48000.f / rate * .92f : .94f; if (rate < 4000) rate = 48000; c->rate = rate; c->n = TAPS / 2; memset(c->b, 0, sizeof(c->b)); c->at = 0; c->step = ((uint64_t)rate << 32) / 48000;
   for (p = 0; p <= 256; p++) { float f[TAPS], sum = 0; for (k = 0; k < TAPS; k++) { float x = k - (TAPS / 2 - 1) - p / 256.f, y = (float)M_PI * x, w = .42f + .5f * cosf(y / (TAPS / 2)) + .08f * cosf(2 * y / (TAPS / 2)); if (fabsf(x) >= TAPS / 2) w = 0; f[k] = (fabsf(x) < 1e-6f ? cut : sinf(y * cut) / y) * w; sum += f[k]; } for (k = 0; k < TAPS; k++) c->tab[p][k] = (int16_t)lrintf(f[k] / sum * 16384); }
}
static void conv_put(conv_t *c, const int16_t (*s)[2], int n)
{
   int16_t out[1024][2]; int m = 0;
   if (c->rate == 48000) { store_put(s, n); return; }
   while (n > 0 && !st_quit && !stop)
   {
      int k = 4096 + TAPS - c->n, i, used; if (k > n) k = n; memcpy(c->b + c->n, s, k * 4); c->n += k; s += k; n -= k;
      while ((int)(c->at >> 32) + TAPS <= c->n)
      {
         const int16_t *t = c->tab[(uint32_t)c->at >> 24], (*b)[2] = (const int16_t (*)[2])(c->b + (c->at >> 32)); int l = 8192, r = 8192;
         for (i = 0; i < TAPS; i++) { l += b[i][0] * t[i]; r += b[i][1] * t[i]; }
         l >>= 14; r >>= 14; out[m][0] = l > 32767 ? 32767 : l < -32768 ? -32768 : l; out[m][1] = r > 32767 ? 32767 : r < -32768 ? -32768 : r; c->at += c->step;
         if (++m == 1024) { store_put((const int16_t (*)[2])out, m); m = 0; }
      }
      used = (int)(c->at >> 32); if (used > c->n) used = c->n; memmove(c->b, c->b + used, (c->n - used) * 4); c->n -= used; c->at -= (uint64_t)used << 32;
   }
   if (m) store_put((const int16_t (*)[2])out, m);
}

/* ---- a file as memory; the system reads and forgets it as needed */
typedef struct { const uint8_t *d; size_t n; } view_t;
static int view_open(view_t *v, const char *path)
{
   struct stat s; int d = open(path, O_RDONLY); v->d = NULL; v->n = 0; if (d < 0) return 0;
   if (!fstat(d, &s) && s.st_size > 0 && s.st_size < 0x40000000) { void *p = mmap(NULL, s.st_size, PROT_READ, MAP_PRIVATE, d, 0); if (p != MAP_FAILED) { v->d = p; v->n = s.st_size; } }
   close(d); return v->d != NULL;
}
static void view_close(view_t *v) { if (v->d) munmap((void *)v->d, v->n); v->d = NULL; }

/* ---- the console's own FFmpeg, for M4A and AAC. Looked up when needed, so that the rest works without it */
#define FF(X) X(int, avformat_open_input, (AVFormatContext **, const char *, void *, AVDictionary **)) X(int, avformat_find_stream_info, (AVFormatContext *, AVDictionary **)) X(void, avformat_close_input, (AVFormatContext **)) X(int, av_read_frame, (AVFormatContext *, AVPacket *)) \
   X(int, av_seek_frame, (AVFormatContext *, int, int64_t, int)) X(int, av_find_best_stream, (AVFormatContext *, int, int, int, void *, int)) X(unsigned, avformat_version, (void))
#define FC(X) X(void *, avcodec_find_decoder, (int)) X(AVCodecContext *, avcodec_alloc_context3, (const void *)) X(int, avcodec_parameters_to_context, (AVCodecContext *, const AVCodecParameters *)) X(int, avcodec_open2, (AVCodecContext *, const void *, void *)) \
   X(int, avcodec_send_packet, (AVCodecContext *, const AVPacket *)) X(int, avcodec_receive_frame, (AVCodecContext *, AVFrame *)) X(void, avcodec_free_context, (AVCodecContext **)) X(void, avcodec_flush_buffers, (AVCodecContext *)) X(AVPacket *, av_packet_alloc, (void)) X(void, av_packet_unref, (AVPacket *)) X(void, av_packet_free, (AVPacket **))
#define FU(X) X(AVFrame *, av_frame_alloc, (void)) X(void, av_frame_free, (AVFrame **)) X(AVDictionaryEntry *, av_dict_get, (const AVDictionary *, const char *, const AVDictionaryEntry *, int)) X(void, av_log_set_level, (int))
static struct {
#define X(r, n, a) r (*n) a;
   FF(X) FC(X) FU(X)
#undef X
} ff;
static int ff_ready(void)
{
   static int state; void *u, *c, *f; if (state) return state > 0;
   state = -1; u = dlopen("libavutil.so.56", RTLD_NOW | RTLD_GLOBAL); c = dlopen("libavcodec.so.58", RTLD_NOW | RTLD_GLOBAL); f = dlopen("libavformat.so.58", RTLD_NOW | RTLD_GLOBAL);
   if (!u || !c || !f) { fprintf(stderr, "[media] no FFmpeg: %s\n", dlerror()); return 0; }
#define X(r, n, a) if (!(ff.n = (r (*) a)dlsym(lib, #n))) { fprintf(stderr, "[media] FFmpeg lacks %s\n", #n); return 0; }
   { void *lib = f; FF(X) lib = c; FC(X) lib = u; FU(X) }
#undef X
   if (ff.avformat_version() >> 16 != LIBAVFORMAT_VERSION_MAJOR) return 0;
   ff.av_log_set_level(8); state = 1; return 1;
}

/* ---- decoders: all give 16-bit stereo at the file's own rate */
enum { D_MP3 = 1, D_FLAC, D_OGG, D_WAV, D_FF, D_MP4 };
typedef struct
{
   int kind, rate; double length, at; view_t v; char title[160], artist[160], album[160]; pic_t art;
   size_t pos, first, last; drmp3dec mp3; const uint8_t *toc; int per_frame;      /* MP3; pos, first, last also for WAV */
   drflac *flac; struct flac_in *fin; stb_vorbis *ogg; int ch, bits, isfloat;
   AVFormatContext *fc; AVCodecContext *cc; AVPacket *pk; AVFrame *fr; int track, waiting;
   uint32_t *spot, *size, count, next; double tick;      /* MP4: where each piece is, its length, and seconds in a piece */
} dec_t;
static void set_text(char *to, size_t room, const uint8_t *s, size_t n, int code)      /* 0 Latin-1, 1 and 2 UTF-16, 3 UTF-8 */
{
   size_t k = 0, i = 0; int big = code == 2; if (*to) return;
   if (code == 3) { while (i < n && s[i] && k < room - 1) to[k++] = s[i++]; to[k] = 0; }
   else
   {
      if (code && n >= 2 && ((s[0] == 0xff && s[1] == 0xfe) || (s[0] == 0xfe && s[1] == 0xff))) { big = s[0] == 0xfe; i = 2; }
      while (i + (code ? 1 : 0) < n && k < room - 4) { unsigned c = code ? big ? s[i] << 8 | s[i + 1] : s[i + 1] << 8 | s[i] : s[i]; i += code ? 2 : 1; if (!c) break; if (c < 128) to[k++] = c; else if (c < 0x800) { to[k++] = 0xc0 | c >> 6; to[k++] = 0x80 | (c & 63); } else { to[k++] = 0xe0 | c >> 12; to[k++] = 0x80 | (c >> 6 & 63); to[k++] = 0x80 | (c & 63); } }
      to[k] = 0;
   }
   { char *t = trim(to); memmove(to, t, strlen(t) + 1); }
}
static uint32_t be32(const uint8_t *p) { return (uint32_t)p[0] << 24 | p[1] << 16 | p[2] << 8 | p[3]; }
static uint32_t le32(const uint8_t *p) { return (uint32_t)p[3] << 24 | p[2] << 16 | p[1] << 8 | p[0]; }
static uint32_t sync7(const uint8_t *p) { return (p[0] & 127) << 21 | (p[1] & 127) << 14 | (p[2] & 127) << 7 | (p[3] & 127); }
static size_t id3(dec_t *d)      /* returns where the sound starts */
{
   const uint8_t *b = d->v.d; size_t n = d->v.n, end, i = 10; int ver, z; if (n < 10 || memcmp(b, "ID3", 3)) return 0;
   ver = b[3]; end = 10 + sync7(b + 6); if (end > n) end = n; if (b[5] & 0x40 && ver > 2 && i + 4 < end) i += ver == 4 ? sync7(b + 10) : be32(b + 10) + 4;
   z = ver == 2 ? 6 : 10;
   while (i + z < end && b[i])
   {
      const uint8_t *t = b + i, *p = t + z; size_t l = ver == 2 ? t[3] << 16 | t[4] << 8 | t[5] : ver == 4 ? sync7(t + 4) : be32(t + 4); if (l > end - i - z || !l) break;
      if (!memcmp(t, ver == 2 ? "TT2" : "TIT2", ver == 2 ? 3 : 4)) set_text(d->title, 160, p + 1, l - 1, *p); else if (!memcmp(t, ver == 2 ? "TP1" : "TPE1", ver == 2 ? 3 : 4)) set_text(d->artist, 160, p + 1, l - 1, *p); else if (!memcmp(t, ver == 2 ? "TAL" : "TALB", ver == 2 ? 3 : 4)) set_text(d->album, 160, p + 1, l - 1, *p);
      else if (!memcmp(t, ver == 2 ? "PIC" : "APIC", ver == 2 ? 3 : 4) && !d->art.px && l > 20)
      {
         size_t q = 1; if (ver == 2) q += 3; else { while (q < l && p[q]) q++; q++; } q++;
         if (*p == 1 || *p == 2) { while (q + 1 < l && (p[q] || p[q + 1])) q += 2; q += 2; } else { while (q < l && p[q]) q++; q++; }
         if (q < l) pic_from(&d->art, p + q, l - q, 90000, 0);
      }
      i += z + l;
   }
   return end;
}
static void mp3_length(dec_t *d)
{
   static int16_t pcm[DRMP3_MAX_SAMPLES_PER_FRAME]; drmp3dec_frame_info in; const uint8_t *p, *x = NULL; size_t left; int k; memset(&in, 0, sizeof(in)); drmp3dec_init(&d->mp3);
   for (;;) { left = d->last - d->first; if (left > 1 << 20) left = 1 << 20; k = drmp3dec_decode_frame(&d->mp3, d->v.d + d->first, (int)left, pcm, &in); if (k || !in.frame_bytes) break; d->first += in.frame_bytes; }
   if (!k || !in.hz) return;
   d->rate = in.hz; d->per_frame = k; p = d->v.d + d->first; d->length = in.bitrate_kbps ? (d->last - d->first) / (in.bitrate_kbps * 125.) : 0;
   for (left = 0; left < 200 && d->first + left + 120 < d->last; left++) if (!memcmp(p + left, "Xing", 4) || !memcmp(p + left, "Info", 4)) { x = p + left; break; }
   if (x) { uint32_t f = be32(x + 4), at = 8; if (f & 1) { d->length = (double)be32(x + at) * k / in.hz; at += 4; } if (f & 2) at += 4; if (f & 4) d->toc = x + at; }
   else if (d->first + 36 + 18 < d->last && !memcmp(p + 36, "VBRI", 4)) d->length = (double)be32(p + 36 + 14) * k / in.hz;
}
static void vorbis_words(dec_t *d, const char *s, unsigned n)
{
   if (n > 6 && !strncasecmp(s, "TITLE=", 6)) set_text(d->title, 160, (const uint8_t *)s + 6, n - 6, 3); if (n > 7 && !strncasecmp(s, "ARTIST=", 7)) set_text(d->artist, 160, (const uint8_t *)s + 7, n - 7, 3); if (n > 6 && !strncasecmp(s, "ALBUM=", 6)) set_text(d->album, 160, (const uint8_t *)s + 6, n - 6, 3);
}
typedef struct flac_in { const uint8_t *d; size_t n, at; dec_t *who; } flac_in_t;      /* this copy of dr_flac cannot read from memory by itself */
static size_t flac_get(void *u, void *o, size_t n) { flac_in_t *f = u; if (n > f->n - f->at) n = f->n - f->at; memcpy(o, f->d + f->at, n); f->at += n; return n; }
static drflac_bool32 flac_go(void *u, int by, drflac_seek_origin from) { flac_in_t *f = u; int64_t to = (from == drflac_seek_origin_current ? (int64_t)f->at : 0) + by; if (to < 0 || to > (int64_t)f->n) return 0; f->at = (size_t)to; return 1; }
static void flac_note(void *u, drflac_metadata *m)
{
   const uint8_t *p, *e; uint32_t n, i; dec_t *d = ((flac_in_t *)u)->who;
   if (m->type == DRFLAC_METADATA_BLOCK_TYPE_PICTURE && !d->art.px && m->data.picture.pPictureData) pic_from(&d->art, m->data.picture.pPictureData, m->data.picture.pictureDataSize, 90000, 0);
   if (m->type == DRFLAC_METADATA_BLOCK_TYPE_VORBIS_COMMENT && m->pRawData) { p = m->pRawData; e = p + m->rawDataSize; if (e - p < 8) return; n = p[0] | p[1] << 8 | p[2] << 16 | (uint32_t)p[3] << 24; p += 4; if (n > (size_t)(e - p) - 4) return; p += n; i = p[0] | p[1] << 8 | p[2] << 16 | (uint32_t)p[3] << 24; p += 4; while (i-- && e - p >= 4) { n = p[0] | p[1] << 8 | p[2] << 16 | (uint32_t)p[3] << 24; p += 4; if (n > (size_t)(e - p)) break; vorbis_words(d, (const char *)p, n); p += n; } }
}
static drflac *flac_start(dec_t *d) { if (!(d->fin = calloc(1, sizeof(flac_in_t)))) return NULL; d->fin->d = d->v.d; d->fin->n = d->v.n; d->fin->who = d; return drflac_open_with_metadata(flac_get, flac_go, flac_note, d->fin, NULL); }
static void ogg_words(dec_t *d)      /* the second packet: "\3vorbis", the maker, then the lines */
{
   const uint8_t *p = d->v.d, *e = p + (d->v.n > 60000 ? 60000 : d->v.n); uint32_t n, l; for (; p + 40 < e; p++) if (!memcmp(p, "\3vorbis", 7)) break;
   if (p + 40 >= e) return; p += 7; l = le32(p); if (l > 1000) return; p += 4 + l; if (p + 4 > e) return; n = le32(p); p += 4; while (n-- && p + 4 < e) { l = le32(p); p += 4; if (l > (uint32_t)(e - p)) return; vorbis_words(d, (const char *)p, l); p += l; }
}
static int wav_open(dec_t *d)
{
   const uint8_t *b = d->v.d; size_t i = 12, n = d->v.n; int tag = 0; if (n < 44 || memcmp(b, "RIFF", 4) || memcmp(b + 8, "WAVE", 4)) return 0;
   while (i + 8 <= n) { uint32_t l = le32(b + i + 4); const uint8_t *p = b + i + 8; if (!memcmp(b + i, "fmt ", 4) && i + 24 <= n) { tag = p[0] | p[1] << 8; d->ch = p[2]; d->rate = le32(p + 4); d->bits = p[14]; if (tag == 0xfffe && l >= 26) tag = p[24] | p[25] << 8; } if (!memcmp(b + i, "data", 4)) { d->first = d->pos = i + 8; d->last = l > n - i - 8 ? n : i + 8 + l; break; } i += 8 + (size_t)l + (l & 1); }
   d->isfloat = tag == 3; if (!d->first || !d->ch || !d->rate || (tag != 1 && tag != 3) || d->bits < 8 || d->bits & 7) return 0;
   d->length = (double)(d->last - d->first) / (d->ch * d->bits / 8) / d->rate; return 1;
}
/* M4A files. The console's FFmpeg keeps their index in the video chip's memory and reads outside it, so the file is read here and FFmpeg only decodes */
static const uint8_t *box(const uint8_t *p, const uint8_t *e, const char *name, const uint8_t **end)      /* finds a box, returns its contents */
{
   while (e - p >= 8) { uint64_t l = be32(p); int h = 8; if (l == 1 && e - p >= 16) { l = (uint64_t)be32(p + 8) << 32 | be32(p + 12); h = 16; } else if (!l) l = e - p; if (l < (uint64_t)h || l > (uint64_t)(e - p)) l = e - p; if (l < (uint64_t)h) return NULL; if (!memcmp(p + 4, name, 4)) { *end = p + l; return p + h; } p += l; }
   return NULL;
}
static const uint8_t *path_to(const uint8_t *p, const uint8_t *e, const char *way, const uint8_t **end) { char n[5] = ""; *end = e; while (p && *way) { memcpy(n, way, 4); way += 4; p = box(p, *end, n, end); } return p; }
static void mp4_words(dec_t *d, const uint8_t *m, const uint8_t *me)
{
   static const char *const k[] = { "\251nam", "\251ART", "\251alb", "covr" }; const uint8_t *p, *e, *q, *qe; int i; char *to[] = { d->title, d->artist, d->album };
   if (!(p = path_to(m, me, "udtameta", &e)) || e - p < 12) return; if (memcmp(p + 4, "hdlr", 4)) p += 4; if (!(p = box(p, e, "ilst", &e))) return;
   for (i = 0; i < 4; i++) if ((q = box(p, e, k[i], &qe)) && (q = box(q, qe, "data", &qe)) && qe - q > 8) { if (i < 3) set_text(to[i], 160, q + 8, qe - q - 8, 3); else if (!d->art.px) pic_from(&d->art, q + 8, qe - q - 8, 90000, 0); }
}
static int mp4_open(dec_t *d)
{
   const uint8_t *f = d->v.d, *fe = f + d->v.n, *m, *me, *t, *te, *s, *se, *q, *qe, *c, *ce, *z, *ze, *x = NULL; uint32_t i, j, k, n, runs, chunks, scale, wide, at, xn = 0; int id = 0, ch, rate; void *dc; AVCodecParameters a;
   if (!(m = box(f, fe, "moov", &me))) return 0;
   for (t = m; (t = box(t, me, "trak", &te)); t = te) if ((q = path_to(t, te, "mdiahdlr", &qe)) && qe - q >= 12 && !memcmp(q + 8, "soun", 4)) break;
   if (!t || !(q = path_to(t, te, "mdiamdhd", &qe)) || qe - q < (*q ? 24 : 16)) return 0; scale = be32(q + (*q ? 20 : 12)); if (!scale) return 0;
   if (!(s = path_to(t, te, "mdiaminfstbl", &se)) || !(q = box(s, se, "stsd", &qe)) || qe - q < 8 + 36) return 0;
   q += 8; if (be32(q) >= 36 && be32(q) < (uint32_t)(qe - q)) qe = q + be32(q); ch = q[25]; rate = be32(q + 32) >> 16; j = q[17] == 1 ? 52 : q[17] == 2 ? 72 : 36; if ((uint32_t)(qe - q) < j) return 0;
   if (!memcmp(q + 4, "alac", 4)) { id = AV_CODEC_ID_ALAC; if (!(x = box(q + j, qe, "alac", &ce))) return 0; x -= 8; xn = ce - x; }      /* the decoder wants the box's own head too */
   else if (!memcmp(q + 4, "mp4a", 4))
   {
      if (!(c = box(q + j, qe, "esds", &ce)) && !(c = path_to(q + j, qe, "waveesds", &ce))) return 0; c += 4; id = AV_CODEC_ID_AAC;
      while (c + 2 < ce) { int tag = *c++; uint32_t l = 0; for (i = 0; i < 4 && c < ce; i++) { l = l << 7 | (*c & 127); if (!(*c++ & 128)) break; } if (tag == 3) { if (ce - c < 3) return 0; i = c[2]; c += 3 + (i & 128 ? 2 : 0); if (i & 64 && c < ce) c += 1 + *c; c += i & 32 ? 2 : 0; } else if (tag == 4) { if (ce - c < 13) return 0; if (*c == 0x6b || *c == 0x69) id = AV_CODEC_ID_MP3; c += 13; } else if (tag == 5) { if (l > (uint32_t)(ce - c)) return 0; x = c; xn = l; break; } else break; }
   }
   else { fprintf(stderr, "[media] sound type %.4s is not one we know\n", (const char *)q + 4); return 0; }
   if (!(z = box(s, se, "stsz", &ze)) || ze - z < 12 || !(c = box(s, se, "stsc", &ce)) || ce - c < 8) return 0; wide = 4; if (!(q = box(s, se, "stco", &qe))) { wide = 8; if (!(q = box(s, se, "co64", &qe))) return 0; } if (qe - q < 8) return 0;
   n = be32(z + 8); k = be32(z + 4); if (!k && n > (uint32_t)(ze - z - 12) / 4) n = (ze - z - 12) / 4; chunks = be32(q + 4); if (chunks > (uint32_t)(qe - q - 8) / wide) chunks = (qe - q - 8) / wide; runs = be32(c + 4); if (runs > (uint32_t)(ce - c - 8) / 12) runs = (ce - c - 8) / 12;
   if (!n || n > 4000000 || !runs || !(d->spot = malloc(n * 4)) || !(d->size = malloc(n * 4))) return 0;
   for (i = j = 0; i < chunks && d->count < n; i++)
   {
      uint32_t many, a; while (j + 1 < runs && be32(c + 8 + (j + 1) * 12) <= i + 1) j++; many = be32(c + 8 + j * 12 + 4); at = be32(q + 8 + i * wide + (wide - 4)); if (wide == 8 && be32(q + 8 + i * 8)) break;
      for (a = 0; a < many && d->count < n; a++) { uint32_t l = k ? k : be32(z + 12 + d->count * 4); if (at > d->v.n || l > d->v.n - at) { i = chunks; break; } d->spot[d->count] = at; d->size[d->count++] = l; at += l; }
   }
   if (!d->count || !(q = box(s, se, "stts", &qe)) || qe - q < 16 || !be32(q + 12)) return 0; d->tick = (double)be32(q + 12) / scale; d->length = d->count * d->tick;
   memset(&a, 0, sizeof(a)); a.codec_type = AVMEDIA_TYPE_AUDIO; a.codec_id = id; a.format = -1; a.extradata = (uint8_t *)x; a.extradata_size = xn; a.sample_rate = rate ? rate : (int)scale; a.channels = ch ? ch : 2; if (id == AV_CODEC_ID_ALAC) a.bits_per_coded_sample = 16;
   if (!ff_ready() || !(dc = ff.avcodec_find_decoder(id)) || !(d->cc = ff.avcodec_alloc_context3(dc)) || ff.avcodec_parameters_to_context(d->cc, &a) < 0 || ff.avcodec_open2(d->cc, dc, NULL) < 0) { fprintf(stderr, "[media] no decoder for sound type %x\n", id); return 0; }
   d->rate = a.sample_rate; mp4_words(d, m, me); d->pk = ff.av_packet_alloc(); d->fr = ff.av_frame_alloc(); return d->pk && d->fr;
}
static void ff_text(dec_t *d, const char *k, char *to) { AVDictionaryEntry *e = ff.av_dict_get(d->fc->metadata, k, NULL, 0); if (e && e->value) set_text(to, 160, (const uint8_t *)e->value, strlen(e->value), 3); }
static int ff_open(dec_t *d, const char *path)
{
   unsigned i; void *c; int e; if (!ff_ready()) return 0; if ((e = ff.avformat_open_input(&d->fc, path, NULL, NULL)) < 0) { fprintf(stderr, "[media] FFmpeg cannot open it: %d\n", e); return 0; }
   ff.avformat_find_stream_info(d->fc, NULL); if ((d->track = ff.av_find_best_stream(d->fc, AVMEDIA_TYPE_AUDIO, -1, -1, NULL, 0)) < 0) { fprintf(stderr, "[media] no sound track: %d\n", d->track); return 0; }
   if (!(c = ff.avcodec_find_decoder(d->fc->streams[d->track]->codecpar->codec_id)) || !(d->cc = ff.avcodec_alloc_context3(c)) || ff.avcodec_parameters_to_context(d->cc, d->fc->streams[d->track]->codecpar) < 0 || ff.avcodec_open2(d->cc, c, NULL) < 0) { fprintf(stderr, "[media] no decoder for sound type %x\n", d->fc->streams[d->track]->codecpar->codec_id); return 0; }
   d->pk = ff.av_packet_alloc(); d->fr = ff.av_frame_alloc(); d->rate = d->cc->sample_rate; d->length = d->fc->duration > 0 ? d->fc->duration / 1e6 : 0;
   ff_text(d, "title", d->title); ff_text(d, "artist", d->artist); ff_text(d, "album", d->album);
   for (i = 0; i < d->fc->nb_streams; i++) if (d->fc->streams[i]->disposition & AV_DISPOSITION_ATTACHED_PIC && !d->art.px) pic_from(&d->art, d->fc->streams[i]->attached_pic.data, d->fc->streams[i]->attached_pic.size, 90000, 0);
   return d->pk && d->fr;
}
static void dec_close(dec_t *d)
{
   if (d->flac) drflac_close(d->flac); free(d->fin); if (d->ogg) stb_vorbis_close(d->ogg); if (d->pk) ff.av_packet_free(&d->pk); if (d->fr) ff.av_frame_free(&d->fr); if (d->cc) ff.avcodec_free_context(&d->cc); if (d->fc) ff.avformat_close_input(&d->fc);
   free(d->spot); free(d->size); view_close(&d->v); pic_free(&d->art); memset(d, 0, sizeof(*d));
}
static int dec_open(dec_t *d, const char *path)
{
   int e = 0; memset(d, 0, sizeof(*d)); if (!view_open(&d->v, path)) return 0;
   if (d->v.n > 4 && !memcmp(d->v.d, "fLaC", 4) && (d->flac = flac_start(d))) { d->kind = D_FLAC; d->rate = d->flac->sampleRate; d->ch = d->flac->channels; d->length = (double)d->flac->totalPCMFrameCount / d->rate; }
   else if (d->v.n > 4 && !memcmp(d->v.d, "OggS", 4) && (d->ogg = stb_vorbis_open_memory(d->v.d, d->v.n, &e, NULL))) { stb_vorbis_info i = stb_vorbis_get_info(d->ogg); d->kind = D_OGG; d->rate = i.sample_rate; d->length = (double)stb_vorbis_stream_length_in_samples(d->ogg) / d->rate; ogg_words(d); }
   else if (wav_open(d)) d->kind = D_WAV;
   else if (in_list(path, "mp3"))
   {
      d->first = id3(d); d->last = d->v.n; if (d->last > 128 && !memcmp(d->v.d + d->last - 128, "TAG", 3)) { const uint8_t *t = d->v.d + d->last - 128; d->last -= 128; set_text(d->title, 31, t + 3, 30, 0); set_text(d->artist, 31, t + 33, 30, 0); set_text(d->album, 31, t + 63, 30, 0); }
      if (d->last <= d->first) d->first = 0;
      mp3_length(d); d->pos = d->first; d->kind = D_MP3; if (!d->rate) { dec_close(d); return 0; }
   }
   else if (d->v.n > 12 && !memcmp(d->v.d + 4, "ftyp", 4)) { if (mp4_open(d)) d->kind = D_MP4; }
   else if (ff_open(d, path)) d->kind = D_FF;
   if (!d->kind || d->rate < 4000) { dec_close(d); return 0; }
   return 1;
}
static int16_t to16(float f) { int v = (int)lrintf(f * 32767); return v > 32767 ? 32767 : v < -32768 ? -32768 : v; }
static int dec_read(dec_t *d, int16_t (*o)[2], int room)      /* room: at least 4096. 0 = the end */
{
   int n = 0, i;
   if (d->kind == D_MP3)
   {
      static int16_t t[DRMP3_MAX_SAMPLES_PER_FRAME]; drmp3dec_frame_info in; memset(&in, 0, sizeof(in));
      while (!n && d->pos < d->last) { size_t l = d->last - d->pos; n = drmp3dec_decode_frame(&d->mp3, d->v.d + d->pos, l > 65536 ? 65536 : (int)l, t, &in); if (!in.frame_bytes) return 0; d->pos += in.frame_bytes; }
      for (i = 0; i < n; i++) { o[i][0] = t[i * in.channels]; o[i][1] = t[i * in.channels + in.channels - 1]; }
   }
   else if (d->kind == D_FLAC) { static int16_t t[1024 * 8]; if (d->ch > 8) return 0; n = (int)drflac_read_pcm_frames_s16(d->flac, 1024, t); for (i = 0; i < n; i++) { o[i][0] = t[i * d->ch]; o[i][1] = t[i * d->ch + (d->ch > 1)]; } }
   else if (d->kind == D_OGG) { static float t[2048]; n = stb_vorbis_get_samples_float_interleaved(d->ogg, 2, t, 2048); if (stb_vorbis_get_info(d->ogg).channels == 1) for (i = 0; i < n; i++) t[i * 2 + 1] = t[i * 2]; for (i = 0; i < n; i++) { o[i][0] = to16(t[i * 2]); o[i][1] = to16(t[i * 2 + 1]); } }
   else if (d->kind == D_WAV)
   {
      int z = d->bits / 8, f = z * d->ch, k; size_t l = (d->last - d->pos) / f; n = l > 2048 ? 2048 : (int)l;
      for (i = 0; i < n; i++, d->pos += f) for (k = 0; k < 2; k++) { const uint8_t *p = d->v.d + d->pos + (d->ch > 1 ? k * z : 0); if (d->isfloat && z == 4) { float v; memcpy(&v, p, 4); o[i][k] = to16(v); } else o[i][k] = z == 1 ? (*p - 128) << 8 : (int16_t)(p[z - 2] | p[z - 1] << 8); }
   }
   else
   {
      while (!n)
      {
         if (!ff.avcodec_receive_frame(d->cc, d->fr))
         {
            AVFrame *r = d->fr; int c = r->channels, f = r->format, planar = f >= AV_SAMPLE_FMT_U8P, k; n = r->nb_samples > room ? room : r->nb_samples;
            for (k = 0; k < 2; k++) { int q = k < c ? k : 0; const uint8_t *p = planar ? r->extended_data[q] : r->extended_data[0]; int s = planar ? 1 : c, at = planar ? 0 : q;
               for (i = 0; i < n; i++, at += s) o[i][k] = f == AV_SAMPLE_FMT_S16 || f == AV_SAMPLE_FMT_S16P ? ((const int16_t *)p)[at] : f == AV_SAMPLE_FMT_S32 || f == AV_SAMPLE_FMT_S32P ? ((const int32_t *)p)[at] >> 16 : f == AV_SAMPLE_FMT_FLT || f == AV_SAMPLE_FMT_FLTP ? to16(((const float *)p)[at]) : 0; }
            if (r->sample_rate > 0 && r->sample_rate != d->rate) d->rate = r->sample_rate;
            break;
         }
         if (d->kind == D_MP4) { if (d->next >= d->count) return 0; ff.av_packet_unref(d->pk); d->pk->data = (uint8_t *)d->v.d + d->spot[d->next]; d->pk->size = d->size[d->next++]; }
         else do { ff.av_packet_unref(d->pk); if (ff.av_read_frame(d->fc, d->pk) < 0) return 0; } while (d->pk->stream_index != d->track);
         ff.avcodec_send_packet(d->cc, d->pk);
      }
   }
   d->at += (double)n / d->rate; return n;
}
static void dec_seek(dec_t *d, double to)
{
   if (to < 0) to = 0; if (d->length > 0 && to > d->length) to = d->length;
   if (d->kind == D_MP3) { double f = d->length > 0 ? to / d->length : 0; if (d->toc && f < 1) { double q = f * 100; int i = (int)q; double a = d->toc[i], b = i < 99 ? d->toc[i + 1] : 256; f = (a + (b - a) * (q - i)) / 256; } d->pos = d->first + (size_t)((d->last - d->first) * f); drmp3dec_init(&d->mp3); }
   else if (d->kind == D_FLAC) drflac_seek_to_pcm_frame(d->flac, (drflac_uint64)(to * d->rate));
   else if (d->kind == D_OGG) { if (to < .05) stb_vorbis_seek_start(d->ogg); else stb_vorbis_seek_frame(d->ogg, (unsigned)(to * d->rate)); }
   else if (d->kind == D_WAV) { int f = d->ch * d->bits / 8; d->pos = d->first + (size_t)(to * d->rate) * f; }
   else if (d->kind == D_MP4) { d->next = (uint32_t)(to / d->tick); ff.avcodec_flush_buffers(d->cc); }
   else { ff.av_seek_frame(d->fc, -1, (int64_t)(to * 1e6), AVSEEK_FLAG_BACKWARD); ff.avcodec_flush_buffers(d->cc); }
   d->at = to;
}
