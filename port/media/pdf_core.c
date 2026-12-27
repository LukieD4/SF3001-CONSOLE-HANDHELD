/* pdf_core.c : the inside of a PDF file: objects, the table that finds them, packing, and the simple kinds of locking */
typedef struct arena { struct arena *next; size_t used, size; char b[] __attribute__((aligned(8))); } arena_t;
static void *take(arena_t **a, size_t n) { void *p; n = (n + 7) & ~(size_t)7; if (!*a || (*a)->used + n > (*a)->size) { size_t s = n > 32000 ? n : 32000; arena_t *q = malloc(sizeof(arena_t) + s); if (!q) exit(1); q->next = *a; q->used = 0; q->size = s; *a = q; } p = (*a)->b + (*a)->used; (*a)->used += n; return memset(p, 0, n); }
static void arena_free(arena_t **a) { while (*a) { arena_t *n = (*a)->next; free(*a); *a = n; } }
static void arena_reset(arena_t **a) { if (*a) { arena_t *k = *a; while (k->next) { arena_t *n = k->next; free(k); k = n; } k->used = 0; *a = k; } }
enum { O_NULL, O_BOOL, O_NUM, O_NAME, O_STR, O_ARR, O_DICT, O_STREAM, O_REF, O_OP };
typedef struct obj { int t, n, num, gen; double v; char *s; struct obj **a; size_t at; } obj;      /* dictionary: a = key, value, key, value... */
typedef struct { const uint8_t *p, *e; arena_t **m; int refs; } lex_t;
typedef struct { size_t at; int kind, gen, stm, busy; obj *o; } slot_t;      /* kind 1: in the file, 2: inside object 'stm', number 'gen' */
static struct { view_t v; slot_t *x; int nx; arena_t *m; obj *root, *trail; obj **pages; int npages; int locked, crypt /* 0 none 1 RC4 2 AES */; uint8_t key[16]; int keyn; } pdf;
static obj nothing; static int is_space(int c) { return c == ' ' || c == '\n' || c == '\r' || c == '\t' || c == '\f' || !c; } static int is_mark(int c) { return c == '(' || c == ')' || c == '<' || c == '>' || c == '[' || c == ']' || c == '{' || c == '}' || c == '/' || c == '%'; }
static int hexv(int c) { return c >= '0' && c <= '9' ? c - '0' : (c | 32) >= 'a' && (c | 32) <= 'f' ? (c | 32) - 'a' + 10 : -1; }
static void lex_space(lex_t *l) { while (l->p < l->e) { if (is_space(*l->p)) l->p++; else if (*l->p == '%') { while (l->p < l->e && *l->p != '\n' && *l->p != '\r') l->p++; } else break; } }
static obj *lex_obj(lex_t *l, int deep)      /* NULL at the end; closing marks come back as O_OP */
{
   obj *o; const uint8_t *s; int c; lex_space(l); if (l->p >= l->e || deep > 60) return NULL; o = take(l->m, sizeof(obj)); s = l->p; c = *s;
   if (c == '/')
   {
      int n = 0; s = ++l->p; while (l->p < l->e && !is_space(*l->p) && !is_mark(*l->p)) l->p++; o->t = O_NAME; o->s = take(l->m, l->p - s + 1);
      for (; s < l->p; s++) if (*s == '#' && l->p - s > 2 && hexv(s[1]) >= 0 && hexv(s[2]) >= 0) { o->s[n++] = hexv(s[1]) << 4 | hexv(s[2]); s += 2; } else o->s[n++] = *s; o->n = n; return o;
   }
   if (c == '(')
   {
      int d = 1, n = 0; for (s = ++l->p; s < l->e && d; s++) { if (*s == '\\') s++; else if (*s == '(') d++; else if (*s == ')') d--; } if (s > l->e) s = l->e; o->t = O_STR; o->s = take(l->m, s - l->p + 1);
      for (d = 1; l->p < l->e; l->p++) { c = *l->p; if (c == '(') d++; if (c == ')' && !--d) { l->p++; break; } if (c == '\\' && l->p + 1 < l->e) { c = *++l->p; if (c >= '0' && c <= '7') { int k = 1; c -= '0'; while (k++ < 3 && l->p + 1 < l->e && l->p[1] >= '0' && l->p[1] <= '7') c = c * 8 + *++l->p - '0'; } else if (c == '\r') { if (l->p + 1 < l->e && l->p[1] == '\n') l->p++; continue; } else if (c == '\n') continue; else c = c == 'n' ? '\n' : c == 'r' ? '\r' : c == 't' ? '\t' : c == 'b' ? '\b' : c == 'f' ? '\f' : c; } o->s[n++] = c; } o->n = n; return o;
   }
   if (c == '<' && l->p + 1 < l->e && l->p[1] == '<')
   {
      obj *k, *v, **t = NULL; int n = 0, room = 0; l->p += 2; o->t = O_DICT;
      while ((k = lex_obj(l, deep + 1))) { if (k->t == O_OP) { if (!strcmp(k->s, ">>")) break; continue; } if (k->t != O_NAME) continue; v = lex_obj(l, deep + 1); if (!v) break; if (v->t == O_OP) { if (!strcmp(v->s, ">>")) break; v = &nothing; } if (n + 2 > room) { obj **q = realloc(t, (room = room ? room * 2 : 32) * sizeof(obj *)); if (!q) break; t = q; } t[n++] = k; t[n++] = v; }
      o->n = n / 2; o->a = take(l->m, n * sizeof(obj *)); if (n) memcpy(o->a, t, n * sizeof(obj *)); free(t); return o;
   }
   if (c == '<') { int n = 0, h = -1; for (s = l->p; s < l->e && *s != '>'; s++) {} o->t = O_STR; o->s = take(l->m, (s - l->p) / 2 + 2); for (l->p++; l->p < s; l->p++) { int v = hexv(*l->p); if (v < 0) continue; if (h < 0) h = v; else { o->s[n++] = h << 4 | v; h = -1; } } if (h >= 0) o->s[n++] = h << 4; o->n = n; l->p = s < l->e ? s + 1 : s; return o; }
   if (c == '[')
   {
      obj *v, **t = NULL; int n = 0, room = 0; l->p++; o->t = O_ARR; while ((v = lex_obj(l, deep + 1))) { if (v->t == O_OP) { if (*v->s == ']') break; continue; } if (n == room) { obj **q = realloc(t, (room = room ? room * 2 : 32) * sizeof(obj *)); if (!q) break; t = q; } t[n++] = v; }
      o->n = n; o->a = take(l->m, n * sizeof(obj *)); if (n) memcpy(o->a, t, n * sizeof(obj *)); free(t); return o;
   }
   if (c == '>' && l->p + 1 < l->e && l->p[1] == '>') { l->p += 2; o->t = O_OP; o->s = (char *)">>"; return o; }
   if (is_mark(c)) { l->p++; o->t = O_OP; o->s = take(l->m, 2); o->s[0] = c; return o; }
   if ((c >= '0' && c <= '9') || c == '+' || c == '-' || c == '.')
   {
      double v = 0, k = 1; int neg = 0, dot = 0, whole = 1; while (l->p < l->e) { c = *l->p; if (c == '-') neg = 1; else if (c == '.') { dot = 1; whole = 0; } else if (c >= '0' && c <= '9') { if (dot) v += (c - '0') * (k /= 10); else v = v * 10 + c - '0'; } else if (c != '+') break; l->p++; }
      o->t = O_NUM; o->v = neg ? -v : v;
      if (l->refs && whole && !neg && l->p < l->e && is_space(*l->p)) { const uint8_t *q = l->p; int g = 0, d = 0; while (q < l->e && is_space(*q)) q++; while (q < l->e && *q >= '0' && *q <= '9' && d < 6) { g = g * 10 + *q++ - '0'; d++; } if (d && q < l->e && is_space(*q)) { while (q < l->e && is_space(*q)) q++; if (q < l->e && *q == 'R' && (q + 1 == l->e || is_space(q[1]) || is_mark(q[1]))) { l->p = q + 1; o->t = O_REF; o->num = (int)v; o->gen = g; } } }
      return o;
   }
   while (l->p < l->e && !is_space(*l->p) && !is_mark(*l->p)) l->p++; o->n = (int)(l->p - s); o->s = take(l->m, o->n + 1); memcpy(o->s, s, o->n);
   if (!strcmp(o->s, "true") || !strcmp(o->s, "false")) { o->t = O_BOOL; o->v = *o->s == 't'; } else if (!strcmp(o->s, "null")) o->t = O_NULL; else o->t = O_OP; return o;
}
/* ---- locking: MD5, RC4, AES-128. Only files that open without a password */
static void md5(const uint8_t *d, size_t n, uint8_t out[16])
{
   static const uint8_t r[] = { 7, 12, 17, 22, 5, 9, 14, 20, 4, 11, 16, 23, 6, 10, 15, 21 }; static uint32_t k[64]; uint32_t h[4] = { 0x67452301, 0xefcdab89, 0x98badcfe, 0x10325476 }; size_t i, m = ((n + 8) / 64 + 1) * 64; uint8_t *b = calloc(m, 1); int j; if (!b) return; if (!k[0]) for (j = 0; j < 64; j++) k[j] = (uint32_t)(long long)floor(fabs(sin(j + 1.)) * 4294967296.);
   memcpy(b, d, n); b[n] = 0x80; for (j = 0; j < 8; j++) b[m - 8 + j] = (uint8_t)((uint64_t)n * 8 >> (8 * j));
   for (i = 0; i < m; i += 64) { uint32_t a = h[0], c = h[1], e = h[2], f = h[3]; for (j = 0; j < 64; j++) { uint32_t g, t; int x; if (j < 16) { g = (c & e) | (~c & f); x = j; } else if (j < 32) { g = (f & c) | (~f & e); x = (5 * j + 1) & 15; } else if (j < 48) { g = c ^ e ^ f; x = (3 * j + 5) & 15; } else { g = e ^ (c | ~f); x = 7 * j & 15; } g += a + k[j] + le32(b + i + x * 4); a = f; f = e; e = c; t = r[j / 16 * 4 + (j & 3)]; c += g << t | g >> (32 - t); } h[0] += a; h[1] += c; h[2] += e; h[3] += f; }
   for (j = 0; j < 16; j++) out[j] = h[j / 4] >> (8 * (j & 3)); free(b);
}
static void rc4(const uint8_t *key, int n, uint8_t *d, size_t l) { uint8_t s[256], t; int i, j = 0; size_t k; for (i = 0; i < 256; i++) s[i] = i; for (i = 0; i < 256; i++) { j = (j + s[i] + key[i % n]) & 255; t = s[i]; s[i] = s[j]; s[j] = t; } for (i = j = 0, k = 0; k < l; k++) { i = (i + 1) & 255; j = (j + s[i]) & 255; t = s[i]; s[i] = s[j]; s[j] = t; d[k] ^= s[(s[i] + s[j]) & 255]; } }
static size_t aes(const uint8_t *key, uint8_t *d, size_t l)      /* CBC, the first 16 bytes start the chain; returns the new length */
{
   static uint8_t sb[256], is[256]; uint8_t w[176], s[16], iv[16], x[16]; int i, j, r; size_t k, o = 0; if (!sb[0]) { uint8_t p = 1, q = 1; do { p = p ^ (p << 1) ^ (p & 0x80 ? 0x1b : 0); q ^= q << 1; q ^= q << 2; q ^= q << 4; if (q & 0x80) q ^= 9; { uint8_t v = q ^ (q << 1 | q >> 7) ^ (q << 2 | q >> 6) ^ (q << 3 | q >> 5) ^ (q << 4 | q >> 4) ^ 0x63; sb[p] = v; is[v] = p; } } while (p != 1); sb[0] = 0x63; is[0x63] = 0; }
   memcpy(w, key, 16); for (i = 16, r = 1; i < 176; i += 4) { uint8_t t[4]; memcpy(t, w + i - 4, 4); if (!(i & 15)) { uint8_t a = t[0]; t[0] = sb[t[1]] ^ r; t[1] = sb[t[2]]; t[2] = sb[t[3]]; t[3] = sb[a]; r = r << 1 ^ (r & 0x80 ? 0x11b : 0); } for (j = 0; j < 4; j++) w[i + j] = w[i + j - 16] ^ t[j]; }
   if (l < 32) return 0; memcpy(iv, d, 16);
   for (k = 16; k + 16 <= l; k += 16, o += 16)
   {
      memcpy(x, d + k, 16); for (i = 0; i < 16; i++) s[i] = x[i] ^ w[160 + i];
      for (r = 9; r >= 0; r--) { uint8_t t[16]; for (i = 0; i < 16; i++) t[(i + (i & 3) * 4) & 15] = is[s[i]]; for (i = 0; i < 16; i++) s[i] = t[i] ^ w[r * 16 + i]; if (r) for (i = 0; i < 16; i += 4) { uint8_t *c = s + i, a[4]; memcpy(a, c, 4); for (j = 0; j < 4; j++) { int z, m; uint8_t v = 0; static const uint8_t mul[4] = { 14, 11, 13, 9 }; for (z = 0; z < 4; z++) { uint8_t b = a[(j + z) & 3]; for (m = mul[z]; m; m >>= 1) { if (m & 1) v ^= b; b = b << 1 ^ (b & 0x80 ? 0x1b : 0); } } c[j] = v; } } }
      for (i = 0; i < 16; i++) d[o + i] = s[i] ^ iv[i]; memcpy(iv, x, 16);
   }
   return o && d[o - 1] <= 16 && d[o - 1] ? o - d[o - 1] : o;
}
static size_t unlock(uint8_t *d, size_t n, int num, int gen) { uint8_t k[32], h[16]; int l = pdf.keyn; if (!pdf.crypt) return n; memcpy(k, pdf.key, l); k[l++] = num; k[l++] = num >> 8; k[l++] = num >> 16; k[l++] = gen; k[l++] = gen >> 8; if (pdf.crypt == 2) { memcpy(k + l, "sAlT", 4); l += 4; } md5(k, l, h); l = pdf.keyn + 5 > 16 ? 16 : pdf.keyn + 5; if (pdf.crypt == 2) return aes(h, d, n); rc4(h, l, d, n); return n; }
static void unlock_words(obj *o, int num, int gen, int deep) { int i; if (!o || deep > 20) return; if (o->t == O_STR) o->n = (int)unlock((uint8_t *)o->s, o->n, num, gen); else if (o->t == O_ARR) for (i = 0; i < o->n; i++) unlock_words(o->a[i], num, gen, deep + 1); else if (o->t == O_DICT || o->t == O_STREAM) for (i = 0; i < o->n; i++) unlock_words(o->a[i * 2 + 1], num, gen, deep + 1); }

static obj *get(obj *o, const char *key); static uint8_t *data_of(obj *s, size_t *n, const char **left, obj **how);
static obj *read_at(size_t at, int *num)      /* "12 0 obj ..." */
{
   lex_t l = { pdf.v.d + at, pdf.v.d + pdf.v.n, &pdf.m, 1 }; obj *a, *b, *c, *o; if (at >= pdf.v.n) return NULL; a = lex_obj(&l, 0); b = lex_obj(&l, 0); c = lex_obj(&l, 0); if (!a || !b || !c || a->t != O_NUM || c->t != O_OP || strcmp(c->s, "obj")) return NULL;
   if (num) *num = (int)a->v; if (!(o = lex_obj(&l, 0))) return NULL; o->num = o->t == O_REF ? o->num : (int)a->v; if (o->t != O_REF) o->gen = (int)b->v;
   if (o->t == O_DICT) { lex_space(&l); if (l.p + 6 < l.e && !memcmp(l.p, "stream", 6)) { l.p += 6; if (l.p < l.e && *l.p == '\r') l.p++; if (l.p < l.e && *l.p == '\n') l.p++; o->t = O_STREAM; o->at = l.p - pdf.v.d; } } return o;
}
static obj *object(int num)
{
   slot_t *x; if (num < 0 || num >= pdf.nx) return &nothing; x = &pdf.x[num]; if (x->o) return x->o; if (!x->kind || x->busy) return &nothing; x->busy = 1;
   if (x->kind == 1) { int k = -1; obj *o = read_at(x->at, &k); if (o && k == num) { if (pdf.crypt && o->t != O_REF) unlock_words(o, num, o->gen, 0); x->o = o; } }
   else
   {
      obj *s = object(x->stm); size_t n; int k = (int)get(s, "N")->v, first = (int)get(s, "First")->v, i; uint8_t *d = s->t == O_STREAM ? data_of(s, &n, NULL, NULL) : NULL;
      if (d) { lex_t l = { d, d + n, &pdf.m, 1 }; for (i = 0; i < k; i++) { obj *a = lex_obj(&l, 0), *b = lex_obj(&l, 0); int id; if (!a || !b) break; id = (int)a->v; if (id >= 0 && id < pdf.nx && pdf.x[id].kind == 2 && pdf.x[id].stm == x->stm && !pdf.x[id].o && first + b->v < n) { lex_t q = { d + first + (int)b->v, d + n, &pdf.m, 1 }; obj *o = lex_obj(&q, 0); if (o) { if (o->t != O_REF) o->num = id; pdf.x[id].o = o; } } } free(d); }
   }
   x->busy = 0; return x->o ? x->o : &nothing;
}
static obj *real(obj *o) { int i = 0; while (o && o->t == O_REF && i++ < 20) o = object(o->num); return o ? o : &nothing; }
static obj *raw_get(obj *o, const char *key) { int i; if (o->t == O_DICT || o->t == O_STREAM) for (i = 0; i < o->n; i++) if (!strcmp(o->a[i * 2]->s, key)) return o->a[i * 2 + 1]; return &nothing; }
static obj *get(obj *o, const char *key) { return real(raw_get(real(o), key)); }
static obj *item(obj *o, int i) { o = real(o); return o->t == O_ARR && i >= 0 && i < o->n ? real(o->a[i]) : &nothing; }
static int named(obj *o, const char *s) { o = real(o); return o->t == O_NAME && !strcmp(o->s, s); }
static double number(obj *o, double other) { o = real(o); return o->t == O_NUM ? o->v : other; }

/* ---- packing */
typedef struct { uint8_t *b; size_t n, room; } out_t;
static int out_room(out_t *o, size_t k) { if (o->n + k + 1 > o->room) { size_t r = (o->n + k) * 2 + 4096; uint8_t *q; if (r > 96u << 20) return 0; if (!(q = realloc(o->b, r))) return 0; o->b = q; o->room = r; } return 1; }
static void out_put(out_t *o, int c) { if (out_room(o, 1)) o->b[o->n++] = c; }
static void flate(const uint8_t *d, size_t n, out_t *o)
{
   z_stream s; int e, raw; for (raw = 0; raw < 2; raw++) { memset(&s, 0, sizeof(s)); if (inflateInit2(&s, raw ? -15 : 15) != Z_OK) return; s.next_in = (uint8_t *)d + (raw && n > 2 ? 2 : 0); s.avail_in = n - (raw && n > 2 ? 2 : 0); o->n = 0; do { if (!out_room(o, 65536)) break; s.next_out = o->b + o->n; s.avail_out = o->room - o->n - 1; { unsigned was = s.avail_out; e = inflate(&s, Z_NO_FLUSH); o->n += was - s.avail_out; } } while (e == Z_OK && (s.avail_in || !s.avail_out)); inflateEnd(&s); if (o->n) return; }
}
static void lzw(const uint8_t *d, size_t n, out_t *o, int early)
{
   static uint16_t prev[4097]; static uint8_t ch[4097], st[4097]; unsigned bits = 0, have = 0, w = 9, next = 258, old = 0xffff, first = 0; size_t i = 0;
   for (;;) { unsigned c, k = 0, x; while (have < w) { if (i >= n) return; bits = bits << 8 | d[i++]; have += 8; } c = bits >> (have - w) & ((1u << w) - 1); have -= w; if (c == 257) return; if (c == 256) { w = 9; next = 258; old = 0xffff; continue; } if (old == 0xffff) { if (c > 255) return; out_put(o, c); old = first = c; continue; } x = c; if (c >= next) { st[k++] = first; x = old; } while (x > 257 && k < 4096) { st[k++] = ch[x]; x = prev[x]; } first = x; st[k++] = x; while (k) out_put(o, st[--k]); if (next < 4096) { prev[next] = old; ch[next++] = first; } old = c; if (next + early >= 1u << w && w < 12) w++; }
}
static void undo_predictor(out_t *o, obj *p)
{
   int pr = (int)number(get(p, "Predictor"), 1), col = (int)number(get(p, "Columns"), 1), c = (int)number(get(p, "Colors"), 1), b = (int)number(get(p, "BitsPerComponent"), 8), bpp = (c * b + 7) / 8, i; size_t row = ((size_t)col * c * b + 7) / 8, y, n; if (pr < 2 || row < 1 || row > 1 << 20) return;
   if (pr == 2) { if (b == 8) for (y = 0; y + row <= o->n; y += row) for (i = bpp; i < (int)row; i++) o->b[y + i] += o->b[y + i - bpp]; return; }
   for (y = 0, n = 0; y + 1 < o->n; y += row + 1, n += row) { int f = o->b[y], len = (int)(o->n - y - 1 < row ? o->n - y - 1 : row); uint8_t *s = o->b + y + 1, *d = o->b + n, *up = n ? d - row : NULL; for (i = 0; i < len; i++) { int l = i >= bpp ? d[i - bpp] : 0, u = up ? up[i] : 0, ul = up && i >= bpp ? up[i - bpp] : 0, v = s[i]; if (f == 1) v += l; else if (f == 2) v += u; else if (f == 3) v += (l + u) / 2; else if (f == 4) { int q = l + u - ul, a = abs(q - l), e = abs(q - u), g = abs(q - ul); v += a <= e && a <= g ? l : e <= g ? u : ul; } d[i] = v; } } o->n = n > o->n ? o->n : n;
}
static uint8_t *data_of(obj *s, size_t *n, const char **left, obj **how)      /* unpacked; a picture format that is left over is named in *left */
{
   size_t len, max; const uint8_t *raw; out_t a = { NULL, 0, 0 }; obj *f, *pa; int i, k; double l; *n = 0; if (left) *left = NULL; if (how) *how = &nothing; s = real(s); if (s->t != O_STREAM || s->at >= pdf.v.n) return NULL;
   raw = pdf.v.d + s->at; max = pdf.v.n - s->at; l = number(get(s, "Length"), -1); len = l >= 0 && l <= max ? (size_t)l : max + 1;
   if (len <= max) { size_t q = len; while (q < max && is_space(raw[q])) q++; if (q + 9 > max || memcmp(raw + q, "endstream", 9)) len = max + 1; }
   if (len > max) { const uint8_t *e = memmem(raw, max, "endstream", 9); len = e ? (size_t)(e - raw) : max; }
   if (!out_room(&a, len)) return NULL; memcpy(a.b, raw, len); a.n = len; if (pdf.crypt && !named(get(s, "Type"), "XRef")) a.n = unlock(a.b, a.n, s->num, s->gen);
   f = get(s, "Filter"); if (f->t == O_NULL) f = get(s, "F"); pa = get(s, "DecodeParms"); if (pa->t == O_NULL) pa = get(s, "DP"); k = f->t == O_ARR ? f->n : f->t == O_NAME;
   for (i = 0; i < k; i++)
   {
      const char *t = (f->t == O_ARR ? item(f, i) : f)->s; obj *p = pa->t == O_ARR ? item(pa, i) : pa; out_t b = { NULL, 0, 0 }; size_t j; if (!t) break;
      if (!strcmp(t, "FlateDecode") || !strcmp(t, "Fl")) { flate(a.b, a.n, &b); undo_predictor(&b, p); } else if (!strcmp(t, "LZWDecode") || !strcmp(t, "LZW")) { lzw(a.b, a.n, &b, (int)number(get(p, "EarlyChange"), 1)); undo_predictor(&b, p); }
      else if (!strcmp(t, "ASCIIHexDecode") || !strcmp(t, "AHx")) { int h = -1; for (j = 0; j < a.n && a.b[j] != '>'; j++) { int v = hexv(a.b[j]); if (v < 0) continue; if (h < 0) h = v; else { out_put(&b, h << 4 | v); h = -1; } } if (h >= 0) out_put(&b, h << 4); }
      else if (!strcmp(t, "ASCII85Decode") || !strcmp(t, "A85")) { uint32_t v = 0; int q = 0, z; for (j = 0; j < a.n && a.b[j] != '~'; j++) { int c = a.b[j]; if (c == 'z' && !q) { for (z = 0; z < 4; z++) out_put(&b, 0); continue; } if (c < '!' || c > 'u') continue; v = v * 85 + c - '!'; if (++q == 5) { for (z = 24; z >= 0; z -= 8) out_put(&b, v >> z); q = 0; v = 0; } } if (q > 1) { int w = q; while (q++ < 5) v = v * 85 + 84; for (z = 0; z < w - 1; z++) out_put(&b, v >> (24 - z * 8)); } }
      else if (!strcmp(t, "RunLengthDecode") || !strcmp(t, "RL")) { for (j = 0; j < a.n && a.b[j] != 128; ) { int c = a.b[j++]; if (c < 128) { while (c-- >= 0 && j < a.n) out_put(&b, a.b[j++]); } else if (j < a.n) { int v = a.b[j++]; c = 257 - c; while (c--) out_put(&b, v); } } }
      else if (!strcmp(t, "Crypt")) continue; else { if (left) *left = t; if (how) *how = p; break; }
      free(a.b); a = b; if (!a.b && !out_room(&a, 1)) return NULL;
   }
   a.b[a.n] = 0; *n = a.n; return a.b;
}
/* ---- where everything is */
static int slots(int n) { if (n > pdf.nx) { slot_t *q; if (n > 8000000 || !(q = realloc(pdf.x, n * sizeof(slot_t)))) return 0; memset(q + pdf.nx, 0, (n - pdf.nx) * sizeof(slot_t)); pdf.x = q; pdf.nx = n; } return 1; }
static void table_stream(obj *k)
{
   size_t n, i; uint8_t *b = data_of(k, &n, NULL, NULL); obj *w = get(k, "W"), *ix = get(k, "Index"); int w0 = (int)item(w, 0)->v, w1 = (int)item(w, 1)->v, w2 = (int)item(w, 2)->v, listed = ix->t == O_ARR, part = 0, id = listed ? (int)item(ix, 0)->v : 0, left = listed ? (int)item(ix, 1)->v : (int)get(k, "Size")->v, z = w0 + w1 + w2, j;
   if (b && z > 0 && w0 >= 0 && w1 >= 0 && w2 >= 0) for (i = 0; i + z <= n; i += z)
   {
      double v[3] = { w0 ? 0 : 1, 0, 0 }; const uint8_t *q = b + i; slot_t *x;
      while (left <= 0) { part++; if (!listed || part * 2 >= ix->n) break; id = (int)item(ix, part * 2)->v; left = (int)item(ix, part * 2 + 1)->v; } if (left <= 0) break;
      for (j = 0; j < w0; j++) v[0] = v[0] * 256 + *q++; for (j = 0; j < w1; j++) v[1] = v[1] * 256 + *q++; for (j = 0; j < w2; j++) v[2] = v[2] * 256 + *q++;
      if (id >= 0 && slots(id + 1) && !(x = &pdf.x[id])->kind) { if (v[0] == 1) { x->kind = 1; x->at = (size_t)v[1]; } else if (v[0] == 2) { x->kind = 2; x->stm = (int)v[1]; x->gen = (int)v[2]; } }
      id++; left--;
   }
   free(b);
}
static int table(size_t at)
{
   int round; for (round = 0; round < 200 && at < pdf.v.n; round++)
   {
      lex_t l = { pdf.v.d + at, pdf.v.d + pdf.v.n, &pdf.m, 1 }; obj *o, *d, *t; lex_space(&l);
      if (l.p + 4 < l.e && !memcmp(l.p, "xref", 4))
      {
         l.p += 4;
         while ((o = lex_obj(&l, 0)) && o->t == O_NUM)
         {
            int first = (int)o->v, n, i; if (!(o = lex_obj(&l, 0)) || o->t != O_NUM) return 0; n = (int)o->v; if (n < 0 || first < 0 || !slots(first + n)) return 0;
            for (i = 0; i < n; i++) { obj *a, *c; slot_t *x = &pdf.x[first + i]; l.refs = 0; a = lex_obj(&l, 0); lex_obj(&l, 0); c = lex_obj(&l, 0); l.refs = 1; if (!a || !c || c->t != O_OP) return 0; if (*c->s == 'n' && !x->kind) { x->kind = 1; x->at = (size_t)a->v; } }
         }
         if (!o || o->t != O_OP || strcmp(o->s, "trailer") || !(d = lex_obj(&l, 0)) || d->t != O_DICT) return 0;
         if (!pdf.trail) pdf.trail = d; t = raw_get(d, "XRefStm"); if (t->t == O_NUM && (o = read_at((size_t)t->v, NULL)) && o->t == O_STREAM) table_stream(o);
      }
      else { if (!(d = read_at(at, NULL)) || d->t != O_STREAM || !named(raw_get(d, "Type"), "XRef")) return 0; if (!pdf.trail) pdf.trail = d; table_stream(d); }
      t = raw_get(d, "Prev"); if (t->t != O_NUM) return 1; at = (size_t)t->v;
   }
   return round > 0;
}
static void rebuild(void)      /* a damaged table: look for every object in the file */
{
   const uint8_t *b = pdf.v.d, *e = b + pdf.v.n, *p = b; int i, k, n; obj *root = NULL; fprintf(stderr, "[media] PDF: rebuilding its table\n"); free(pdf.x); pdf.x = NULL; pdf.nx = 0; pdf.trail = NULL;
   while ((p = memmem(p, e - p, "obj", 3)))
   {
      const uint8_t *q = p; p += 3; if (q - b >= 3 && !memcmp(q - 3, "end", 3)) continue; while (q > b && is_space(q[-1])) q--; { const uint8_t *g = q; while (q > b && isdigit(q[-1])) q--; if (q == g) continue; } { const uint8_t *g = q; while (q > b && is_space(q[-1])) q--; if (q == g) continue; }
      { const uint8_t *g = q; while (q > b && isdigit(q[-1])) q--; if (q == g || g - q > 7) continue; } k = atoi((const char *)q); if (!slots(k + 1)) continue; pdf.x[k].kind = 1; pdf.x[k].at = q - b;
   }
   for (p = b; (p = memmem(p, e - p, "trailer", 7)); ) { lex_t l = { p += 7, e, &pdf.m, 1 }; obj *d = lex_obj(&l, 0); if (d && d->t == O_DICT && raw_get(d, "Root")->t == O_REF) pdf.trail = d; }
   for (n = pdf.nx, i = 0; i < n; i++) if (pdf.x[i].kind == 1)
   {
      lex_t l = { b + pdf.x[i].at, e, &pdf.m, 0 }; const uint8_t *s = l.p, *w = memmem(s, e - s > 400 ? 400 : e - s, "/Type", 5); if (!w) continue; w += 5; while (w < e && is_space(*w)) w++;
      if (e - w > 8 && !memcmp(w, "/ObjStm", 7)) { obj *o = object(i); size_t len; uint8_t *d = o->t == O_STREAM ? data_of(o, &len, NULL, NULL) : NULL; if (d) { lex_t q = { d, d + len, &pdf.m, 0 }; int c = (int)get(o, "N")->v, j; for (j = 0; j < c; j++) { obj *a = lex_obj(&q, 0); if (!a || a->t != O_NUM || !lex_obj(&q, 0)) break; if (slots((int)a->v + 1) && !pdf.x[(int)a->v].kind) { pdf.x[(int)a->v].kind = 2; pdf.x[(int)a->v].stm = i; } } free(d); } }
      else if (e - w > 8 && !memcmp(w, "/XRef", 5) && !pdf.trail) { obj *o = object(i); if (o->t == O_STREAM) pdf.trail = o; } else if (e - w > 10 && !memcmp(w, "/Catalog", 8)) root = object(i);
   }
   if (!pdf.trail) pdf.trail = &nothing; pdf.root = get(pdf.trail, "Root"); if (get(pdf.root, "Pages")->t != O_DICT && root) pdf.root = root; else if (get(pdf.root, "Pages")->t != O_DICT) for (i = 0; i < pdf.nx; i++) if (named(raw_get(object(i), "Type"), "Catalog")) { pdf.root = object(i); break; }
}
static const char *const inherit[] = { "Resources", "MediaBox", "CropBox", "Rotate" };
static void page_tree(obj *n, obj *const from[4], int deep)
{
   static int room; obj *own[4], *k; int i; n = real(n); if (n->t != O_DICT || deep > 40 || pdf.npages > 60000) return;
   for (i = 0; i < 4; i++) { own[i] = get(n, inherit[i]); if (own[i]->t == O_NULL) own[i] = from[i]; }
   k = get(n, "Kids"); if (k->t == O_ARR && !named(get(n, "Type"), "Page")) { for (i = 0; i < k->n; i++) page_tree(k->a[i], own, deep + 1); return; }
   if (pdf.npages == 0) room = 0;
   if (pdf.npages == room) { void *q = realloc(pdf.pages, (room = room ? room * 2 : 256) * sizeof(obj *)); if (!q) return; pdf.pages = q; }
   { obj *p = take(&pdf.m, sizeof(obj)); p->t = O_DICT; p->n = 5; p->num = n->num; p->a = take(&pdf.m, 10 * sizeof(obj *)); for (i = 0; i < 4; i++) { p->a[i * 2] = take(&pdf.m, sizeof(obj)); p->a[i * 2]->t = O_NAME; p->a[i * 2]->s = (char *)inherit[i]; p->a[i * 2 + 1] = own[i]; } p->a[8] = take(&pdf.m, sizeof(obj)); p->a[8]->t = O_NAME; p->a[8]->s = (char *)"Contents"; p->a[9] = get(n, "Contents"); pdf.pages[pdf.npages++] = p; }
}
static int crypt_open(void)      /* 1: readable */
{
   static const uint8_t pad[] = "\x28\xBF\x4E\x5E\x4E\x75\x8A\x41\x64\x00\x4E\x56\xFF\xFA\x01\x08\x2E\x2E\x00\xB6\xD0\x68\x3E\x80\x2F\x0C\xA9\xFE\x64\x53\x69\x7A"; obj *c, *o, *u, *id, *cf; int v, r, n, i; uint8_t b[200], h[16], t[32]; size_t k = 0; int32_t p;
   pdf.crypt = 0; if (raw_get(pdf.trail, "Encrypt")->t == O_NULL) return 1; c = get(pdf.trail, "Encrypt"); if (c->t != O_DICT || !named(get(c, "Filter"), "Standard")) return 0;
   v = (int)number(get(c, "V"), 0); r = (int)number(get(c, "R"), 2); n = (int)number(get(c, "Length"), 40) / 8; if (v == 1) n = 5; if (v == 4) { n = 16; cf = get(get(c, "CF"), get(c, "StmF")->t == O_NAME ? get(c, "StmF")->s : "StdCF"); if (named(get(cf, "CFM"), "AESV2")) i = 2; else if (named(get(cf, "CFM"), "V2")) i = 1; else return 0; } else if (v == 1 || v == 2) i = 1; else return 0;
   if (n < 5 || n > 16) n = 16; o = get(c, "O"); u = get(c, "U"); if (o->n < 32 || u->n < 16) return 0; p = (int32_t)(int64_t)number(get(c, "P"), 0); memcpy(b, pad, 32); memcpy(b + 32, o->s, 32); k = 64; b[k++] = p; b[k++] = p >> 8; b[k++] = p >> 16; b[k++] = p >> 24; id = item(get(pdf.trail, "ID"), 0); if (id->t == O_STR) { int l = id->n > 64 ? 64 : id->n; memcpy(b + k, id->s, l); k += l; } if (r >= 4 && get(c, "EncryptMetadata")->t == O_BOOL && !get(c, "EncryptMetadata")->v) { memset(b + k, 255, 4); k += 4; }
   md5(b, k, h); if (r >= 3) { int j; for (j = 0; j < 50; j++) md5(h, n, h); } memcpy(pdf.key, h, 16); pdf.keyn = n;
   if (r >= 3) { memcpy(b, pad, 32); memcpy(b + 32, id->t == O_STR ? id->s : "", id->t == O_STR ? id->n > 64 ? 64 : id->n : 0); md5(b, 32 + (id->t == O_STR ? id->n > 64 ? 64 : id->n : 0), t); for (v = 0; v < 20; v++) { uint8_t q[16]; int j; for (j = 0; j < n; j++) q[j] = h[j] ^ v; rc4(q, n, t, 16); } if (memcmp(t, u->s, 16)) return 0; } else { memcpy(t, pad, 32); rc4(h, n, t, 32); if (memcmp(t, u->s, 32)) return 0; }
   for (v = 0; v < pdf.nx; v++) pdf.x[v].o = NULL; c->t = O_NULL; pdf.crypt = i; pdf.root = get(pdf.trail, "Root"); return 1;      /* read again, this time unlocked */
}
static void pdf_close(void) { view_close(&pdf.v); free(pdf.x); free(pdf.pages); arena_free(&pdf.m); memset(&pdf, 0, sizeof(pdf)); }
static int pdf_open(const char *path)      /* 1 fine, 0 damaged, -1 locked with a password */
{
   size_t i, from; obj *none[4] = { &nothing, &nothing, &nothing, &nothing }; int ok = 0; memset(&pdf, 0, sizeof(pdf)); if (!view_open(&pdf.v, path) || pdf.v.n < 60) return 0;
   from = pdf.v.n > 2048 ? pdf.v.n - 2048 : 0; for (i = pdf.v.n - 9; i > from; i--) if (!memcmp(pdf.v.d + i, "startxref", 9)) { size_t at = strtoul((const char *)pdf.v.d + i + 9, NULL, 10); ok = at && table(at); break; }
   if (ok && pdf.trail) pdf.root = get(pdf.trail, "Root"); if (!ok || !pdf.root || get(pdf.root, "Pages")->t != O_DICT) { if (!(ok && pdf.trail && raw_get(pdf.trail, "Encrypt")->t != O_NULL)) rebuild(); }
   if (!crypt_open()) return -1;
   page_tree(get(pdf.root, "Pages"), none, 0); if (!pdf.npages) { rebuild(); if (!crypt_open()) return -1; page_tree(get(pdf.root, "Pages"), none, 0); }
   return pdf.npages > 0;
}
