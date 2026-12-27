/* rec_sound.c IN.pcm OUT.wav OUT.pcm : packs sound as record.c does, writes it as a WAV for other players, and unpacks it as the Album does (UNPACK = avi_unpack taken from avi.c) */
#define main rec_main
#include "/port/record/record.c"
#undef main
#include "/tmp/unpack.h"
int main(int c, char **v)
{
   static int16_t in[PER][2]; static uint8_t f[1 << 24]; FILE *i = fopen(v[1], "rb"), *w, *o; int n, k; (void)c; compact = 1; pthread_create(&writer_id, NULL, writer, NULL); st.fd = open("/tmp/x.bin", O_RDWR | O_CREAT | O_TRUNC, 0666); st.path = "/tmp/x.bin";
   while ((n = fread(in, 4, PER, i)) == PER) pack_more((const int16_t (*)[2])in, PER); pack_more(NULL, 0); st.closing = 1; pthread_cond_signal(&st.more); pthread_join(writer_id, NULL);
   n = pread(st.fd, f, sizeof(f), 0); w = fopen(v[2], "wb"); o = fopen(v[3], "wb"); { uint8_t h[60], *p = h; uint32_t d = avi.packs * PACK; p = tag(p, "RIFF", d + 52); memcpy(p, "WAVE", 4); p += 4; p = tag(p, "fmt ", 20); p = u16(p, 17); p = u16(p, 2); p = u32(p, 48000); p = u32(p, 48000 * PACK / PACKED); p = u16(p, PACK); p = u16(p, 4); p = u16(p, 2); p = u16(p, PACKED); p = tag(p, "data", d); fwrite(h, 1, p - h, w); }
   for (k = 0; k + 8 <= n; ) { uint32_t l = f[k + 4] | f[k + 5] << 8 | f[k + 6] << 16; uint32_t q; k += 8; for (q = 0; q < l; q += PACK) { int16_t s[1024][2]; fwrite(f + k + q, 1, PACK, w); avi_unpack(f + k + q, s); fwrite(s, 4, PACKED, o); } k += l; }
   printf("%u blocks\n", avi.packs); return 0;
}
