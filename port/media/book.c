/* book.c : turns EPUB, web pages, FB2 and plain text into one long text with blocks, and lays it out in pages */
enum { B_TEXT, B_HEAD, B_SUB, B_QUOTE, B_ITEM, B_CODE, B_PIC, B_PAGE, B_RULE };
#define BOLD_ON 1
#define BOLD_OFF 2
#define ITAL_ON 3
#define ITAL_OFF 4
#define NEWLINE 5
typedef struct { int kind, at, len, pic, w, h; } block_t;
typedef struct { int at, len, x, y, h, block; short extra, style; } row_t;      /* extra: 1/64 pixels added to each space */
static struct { char *t; int n, room; block_t *b; int nb, broom; row_t *r; int nr, rroom; int *page; int np, proom; zip_t zip; int zipped; char name[200]; } bk;
static void put_char(int c) { if (bk.n + 1 >= bk.room) { char *q = realloc(bk.t, bk.room = bk.room ? bk.room * 2 : 65536); if (!q) exit(1); bk.t = q; } bk.t[bk.n++] = c; }
static void put_utf(unsigned c) { if (c < 0x80) put_char(c); else if (c < 0x800) { put_char(0xc0 | c >> 6); put_char(0x80 | (c & 63)); } else if (c < 0x10000) { put_char(0xe0 | c >> 12); put_char(0x80 | (c >> 6 & 63)); put_char(0x80 | (c & 63)); } else { put_char(0xf0 | c >> 18); put_char(0x80 | (c >> 12 & 63)); put_char(0x80 | (c >> 6 & 63)); put_char(0x80 | (c & 63)); } }
static block_t *block(int kind) { block_t *b; if (bk.nb == bk.broom) { void *q = realloc(bk.b, (bk.broom = bk.broom ? bk.broom * 2 : 1024) * sizeof(block_t)); if (!q) exit(1); bk.b = q; } b = &bk.b[bk.nb++]; memset(b, 0, sizeof(*b)); b->kind = kind; b->at = bk.n; b->pic = -1; return b; }
static void block_end(void)      /* close the last block; drop it if it has nothing to read */
{
   block_t *b; int i, any = 0; if (!bk.nb) return; b = &bk.b[bk.nb - 1]; if (b->kind == B_PIC || b->kind == B_PAGE || b->kind == B_RULE) return;
   while (bk.n > b->at && (bk.t[bk.n - 1] == ' ' || bk.t[bk.n - 1] == NEWLINE)) bk.n--; b->len = bk.n - b->at; for (i = b->at; i < bk.n; i++) if ((uint8_t)bk.t[i] > ' ') { any = 1; break; } if (!any) { bk.n = b->at; bk.nb--; }
}
#include "gbk.h"
static unsigned cp1252(uint8_t c) { static const uint16_t t[32] = { 0x20ac, 0x81, 0x201a, 0x192, 0x201e, 0x2026, 0x2020, 0x2021, 0x2c6, 0x2030, 0x160, 0x2039, 0x152, 0x8d, 0x17d, 0x8f, 0x90, 0x2018, 0x2019, 0x201c, 0x201d, 0x2022, 0x2013, 0x2014, 0x2dc, 0x2122, 0x161, 0x203a, 0x153, 0x9d, 0x17e, 0x178 }; return c >= 0x80 && c < 0xa0 ? t[c - 0x80] : c; }
static int is_utf8(const uint8_t *s, size_t n) { size_t i = 0; if (n > 200000) n = 200000; while (i < n) { int k = s[i] < 0x80 ? 0 : s[i] >= 0xc2 && s[i] < 0xe0 ? 1 : (s[i] & 0xf0) == 0xe0 ? 2 : s[i] >= 0xf0 && s[i] < 0xf5 ? 3 : -1; if (k < 0) return 0; i++; while (k-- && i < n) if ((s[i++] & 0xc0) != 0x80) return 0; } return 1; }
/* GBK, the usual code of Chinese text files: two bytes a letter, the first above 0x80. In western texts such bytes stand alone */
static int is_gbk(const uint8_t *s, size_t n)
{
   size_t i = 0, high = 0, pair = 0; if (n > 200000) n = 200000;
   while (i + 1 < n) { if (s[i] < 0x81) { i++; continue; } if (s[i] == 0xff || s[i + 1] < 0x40 || s[i + 1] == 0x7f || s[i + 1] == 0xff) return high > 2000 && pair * 10 > high * 9; high++; if (s[i + 1] >= 0xa1) pair++; i += 2; }
   return high > 20 && pair * 10 > high * 7;
}
static char *to_utf8(uint8_t *s, size_t n, size_t *out)      /* takes s, gives back text in UTF-8 */
{
   char *o; size_t i, k = 0; int wide = n > 2 && ((s[0] == 0xff && s[1] == 0xfe) || (s[0] == 0xfe && s[1] == 0xff)), big = wide && s[0] == 0xfe; if (n > 3 && s[0] == 0xef && s[1] == 0xbb && s[2] == 0xbf) { memmove(s, s + 3, n - 2); n -= 3; }
   if (!wide && is_utf8(s, n)) { *out = n; return (char *)s; }
   if (!(o = malloc(n * 3 + 1))) { *out = n; return (char *)s; }
   if (!wide && is_gbk(s, n))
   {
      for (i = 0; i < n; ) { unsigned c = s[i++]; if (c >= 0x81 && c < 0xff && i < n && s[i] >= 0x40 && s[i] != 0x7f && s[i] != 0xff) { c = gbk[(c - 0x81) * 190 + s[i] - (s[i] > 0x7f ? 0x41 : 0x40)]; i++; if (!c) c = 0xfffd; } else if (c > 0x7f) c = c == 0x80 ? 0x20ac : 0xfffd; if (c < 0x80) o[k++] = c; else if (c < 0x800) { o[k++] = 0xc0 | c >> 6; o[k++] = 0x80 | (c & 63); } else { o[k++] = 0xe0 | c >> 12; o[k++] = 0x80 | (c >> 6 & 63); o[k++] = 0x80 | (c & 63); } }
      o[k] = 0; free(s); *out = k; return o;
   }
   for (i = wide ? 2 : 0; i + wide < n; i += 1 + wide) { unsigned c = wide ? big ? s[i] << 8 | s[i + 1] : s[i + 1] << 8 | s[i] : cp1252(s[i]); if (c < 0x80) o[k++] = c; else if (c < 0x800) { o[k++] = 0xc0 | c >> 6; o[k++] = 0x80 | (c & 63); } else { o[k++] = 0xe0 | c >> 12; o[k++] = 0x80 | (c >> 6 & 63); o[k++] = 0x80 | (c & 63); } }
   o[k] = 0; free(s); *out = k; return o;
}
static unsigned entity(const char **p, const char *e)      /* after the & */
{
   static const struct { const char *n; unsigned c; } t[] = { { "amp", '&' }, { "lt", '<' }, { "gt", '>' }, { "quot", '"' }, { "apos", '\'' }, { "nbsp", 0xa0 }, { "mdash", 0x2014 }, { "ndash", 0x2013 }, { "hellip", 0x2026 }, { "lsquo", 0x2018 }, { "rsquo", 0x2019 }, { "ldquo", 0x201c }, { "rdquo", 0x201d }, { "laquo", 0xab }, { "raquo", 0xbb }, { "copy", 0xa9 }, { "reg", 0xae }, { "trade", 0x2122 }, { "bull", 0x2022 }, { "middot", 0xb7 }, { "eacute", 0xe9 }, { "egrave", 0xe8 }, { "agrave", 0xe0 }, { "ccedil", 0xe7 }, { "uuml", 0xfc }, { "ouml", 0xf6 }, { "auml", 0xe4 }, { "szlig", 0xdf }, { "pound", 0xa3 }, { "euro", 0x20ac }, { "deg", 0xb0 }, { "shy", 0xad }, { "times", 0xd7 }, { "frac12", 0xbd }, { "sect", 0xa7 } };
   const char *s = *p, *q = s; unsigned i, c; while (q < e && q - s < 10 && *q != ';' && *q != '<' && *q != ' ') q++; if (q >= e || *q != ';') return '&';
   if (*s == '#') { c = s[1] == 'x' || s[1] == 'X' ? strtoul(s + 2, NULL, 16) : strtoul(s + 1, NULL, 10); *p = q + 1; return c && c < 0x110000 ? c : ' '; }
   for (i = 0; i < sizeof(t) / sizeof(*t); i++) if (strlen(t[i].n) == (size_t)(q - s) && !strncmp(t[i].n, s, q - s)) { *p = q + 1; return t[i].c; } return '&';
}
static int attr(const char *tag, const char *end, const char *name, char *o, size_t room)
{
   size_t l = strlen(name), k = 0; const char *p; *o = 0;
   for (p = tag; p + l + 2 < end; p++) if (isspace((uint8_t)p[-1]) && !strncasecmp(p, name, l)) { const char *q = p + l; char c; while (q < end && isspace((uint8_t)*q)) q++; if (*q++ != '=') continue; while (q < end && isspace((uint8_t)*q)) q++; c = *q; if (c != '"' && c != '\'') continue; q++; while (q < end && *q != c && k < room - 5) { if (*q == '&') { unsigned u; q++; u = entity(&q, end); o[k++] = u < 128 ? u : '?'; } else o[k++] = *q++; } o[k] = 0; return 1; }
   return 0;
}
static void path_join(char *o, size_t room, const char *dir, const char *rel)      /* "OEBPS/text/", "../img/a.jpg" */
{
   char t[600], *p, *s, *part[40]; int n = 0, i; size_t k = 0; char *h; snprintf(t, sizeof(t), "%s%s", *rel == '/' ? "" : dir, rel); if ((h = strchr(t, '#'))) *h = 0;
   for (p = h = t; *p; p++) if (*p == '%' && isxdigit((uint8_t)p[1]) && isxdigit((uint8_t)p[2])) { char x[3] = { p[1], p[2], 0 }; *h++ = (char)strtol(x, NULL, 16); p += 2; } else *h++ = *p; *h = 0;
   for (p = strtok_r(t, "/", &s); p; p = strtok_r(NULL, "/", &s)) { if (!strcmp(p, "..")) { if (n) n--; } else if (strcmp(p, ".") && n < 40) part[n++] = p; } *o = 0; for (i = 0; i < n && k < room; i++) k += snprintf(o + k, room - k, "%s%s", i ? "/" : "", part[i]);
}
static int tag_is(const char *s, int l, const char *list) { while (*list) { int k = (int)strcspn(list, " "); if (k == l && !strncasecmp(s, list, k)) return 1; list += k; list += strspn(list, " "); } return 0; }
static void html(const char *s, size_t n, const char *dir)
{
   const char *e = s + n; int kind = B_TEXT, code = 0, space = 1, quote = 0; const char *b = strcasestr(s, "<body"); if (b && b < e) s = b;
   block(B_TEXT);
   while (s < e)
   {
      if (*s == '<')
      {
         const char *t = s + 1, *q; int close_ = 0, l = 0; if (!strncmp(s, "<!--", 4)) { q = strstr(s + 4, "-->"); if (!q) break; s = q + 3; continue; }
         if (*t == '/') { close_ = 1; t++; } while (t + l < e && (isalnum((uint8_t)t[l]) || t[l] == ':' || t[l] == '-')) l++; if (!(q = memchr(t, '>', e - t))) break;
         if (memchr(t, ':', l)) { const char *c = memchr(t, ':', l); l -= c + 1 - t; t = c + 1; }
         s = q + 1;
         if (!close_ && tag_is(t, l, "script style head binary") && q[-1] != '/') { char x[16]; snprintf(x, sizeof(x), "</%.*s", l, t); if (!(q = strcasestr(s, x)) || !(q = memchr(q, '>', e - q))) break; s = q + 1; continue; }
         if (tag_is(t, l, "p div section article title subtitle h1 h2 h3 h4 h5 h6 li blockquote cite epigraph tr dt dd pre table ul ol body figure figcaption header footer aside center v stanza poem text-author annotation"))
         {
            int k = B_TEXT; if (l == 2 && (*t == 'h' || *t == 'H') && t[1] > '0' && t[1] < '7') k = t[1] == '1' ? B_HEAD : t[1] < '4' ? B_HEAD : B_SUB; else if (tag_is(t, l, "title")) k = B_HEAD; else if (tag_is(t, l, "subtitle")) k = B_SUB; else if (tag_is(t, l, "li")) k = B_ITEM; else if (tag_is(t, l, "blockquote cite epigraph")) quote += close_ ? -1 : 1; else if (tag_is(t, l, "pre")) { code = !close_; k = B_CODE; }
            if (quote < 0) quote = 0;
            if (kind == B_HEAD && tag_is(t, l, "p") ) { put_char(' '); space = 1; continue; }      /* FB2 titles hold paragraphs */
            block_end(); kind = close_ ? code ? B_CODE : B_TEXT : k; block(kind == B_TEXT && quote ? B_QUOTE : kind); space = 1;
         }
         else if (tag_is(t, l, "br")) { put_char(NEWLINE); space = 1; } else if (tag_is(t, l, "hr empty-line")) { block_end(); block(B_RULE); block(B_TEXT); space = 1; }
         else if (tag_is(t, l, "b strong")) put_char(close_ ? BOLD_OFF : BOLD_ON); else if (tag_is(t, l, "i em emphasis")) put_char(close_ ? ITAL_OFF : ITAL_ON); else if (tag_is(t, l, "td th")) { put_char(' '); space = 1; }
         else if (!close_ && tag_is(t, l, "img image") && bk.zipped) { char a[400], p[600]; int i; if (attr(t, q, "src", a, sizeof(a)) || attr(t, q, "xlink:href", a, sizeof(a)) || attr(t, q, "href", a, sizeof(a))) { path_join(p, sizeof(p), dir, a); if ((i = zip_find(&bk.zip, p)) >= 0) { int was = bk.nb ? bk.b[bk.nb - 1].kind : B_TEXT; block_end(); block(B_PIC)->pic = i; put_char(' '); block(was == B_PIC ? B_TEXT : was); space = 1; } } }
         continue;
      }
      { unsigned c; if (*s == '&') { s++; c = entity(&s, e); } else { const char *p = s; c = utf8(&p); s = p; }
         if (code && c == '\n') { put_char(NEWLINE); continue; } if (c == 0xad || c == '\r' || (c < 32 && c != '\n' && c != '\t')) continue;
         if (c == ' ' || c == '\n' || c == '\t') { if (code) put_char(' '); else if (!space) { put_char(' '); space = 1; } continue; } space = 0; put_utf(c); }
   }
   block_end();
}
static int by_len(const void *a, const void *b) { return *(const int *)a - *(const int *)b; }
static void plain(char *s, size_t n)      /* lines broken by hand at a fixed width are joined again */
{
   char *p = s, *e = s + n, *q; int *len = malloc(20000 * sizeof(int)), k = 0, blank = 0, wrapped = 0, mid = 0; while (p < e && k < 20000) { q = memchr(p, '\n', e - p); if (!q) q = e; { int l = (int)(q - p); while (l && isspace((uint8_t)p[l - 1])) l--; if (l) len[k++] = l; else blank++; } p = q + 1; }
   if (k > 20) { qsort(len, k, sizeof(int), by_len); mid = len[k * 9 / 10]; wrapped = blank > 3 && mid >= 40 && mid <= 100 && len[k - 1 - k / 200] <= mid + 25; } free(len);
   for (p = s; p < e; p = q + 1)
   {
      char *a = p, *z; int l; q = memchr(p, '\n', e - p); if (!q) q = e; z = q; while (z > a && isspace((uint8_t)z[-1])) z--; l = (int)(z - a);
      if (!l) { block_end(); if (!wrapped || !bk.nb || bk.b[bk.nb - 1].len) block(B_TEXT); continue; }
      if (!bk.nb || !wrapped || bk.b[bk.nb - 1].len) { block_end(); block(B_TEXT); }
      if (bk.n == bk.b[bk.nb - 1].at) { char t[80]; int i, digits = 0; while (a < z && isspace((uint8_t)*a)) a++; l = (int)(z - a); snprintf(t, sizeof(t), "%.*s", l > 79 ? 79 : l, a); for (i = 0; t[i]; i++) digits += isdigit((uint8_t)t[i]) != 0; (void)digits; if (l < 60 && (!strncasecmp(t, "chapter ", 8) || !strncasecmp(t, "part ", 5) || !strncasecmp(t, "book ", 5) || !strcasecmp(t, "prologue") || !strcasecmp(t, "epilogue"))) bk.b[bk.nb - 1].kind = B_HEAD; } else put_char(' ');
      while (a < z) { uint8_t c = *a++; if (c == '\t') c = ' '; if (c >= 32) put_char(c); }
   }
   block_end();
}
static void markdown(char *s, size_t n)      /* headings, lists, bold, slanted, code; links keep their words */
{
   char *p = s, *e = s + n, *q; int code = 0, open_ = 0; for (; p < e; p = q + 1)
   {
      char *a = p, *z; int h = 0, bold = 0, ital = 0; q = memchr(p, '\n', e - p); if (!q) q = e; z = q; while (z > a && isspace((uint8_t)z[-1])) z--;
      if (z - a >= 3 && !strncmp(a, "```", 3)) { block_end(); code = !code; open_ = 0; if (code) block(B_CODE); continue; } if (code) { while (a < z) put_char(*a++ == '\t' ? ' ' : a[-1]); put_char(NEWLINE); continue; }
      while (a < z && isspace((uint8_t)*a)) a++; if (a == z) { block_end(); open_ = 0; continue; } while (a + h < z && a[h] == '#') h++;
      if (h && h < 7 && a[h] == ' ') { block_end(); block(h < 3 ? B_HEAD : B_SUB); a += h + 1; } else { h = 0; if (z - a >= 3 && strspn(a, "-*_ ") >= (size_t)(z - a)) { block_end(); block(B_RULE); open_ = 0; continue; } if ((*a == '-' || *a == '*' || *a == '+') && a[1] == ' ') { block_end(); block(B_ITEM); a += 2; } else if (*a == '>') { if (!open_) { block_end(); block(B_QUOTE); } else put_char(' '); a++; if (*a == ' ') a++; } else if (!open_) { block_end(); block(B_TEXT); } else put_char(' '); }
      while (a < z)
      {
         if (a + 1 < z && ((*a == '*' && a[1] == '*') || (*a == '_' && a[1] == '_'))) { bold = !bold; put_char(bold ? BOLD_ON : BOLD_OFF); a += 2; continue; } if (*a == '*' && (ital || (a + 1 < z && a[1] != ' '))) { ital = !ital; put_char(ital ? ITAL_ON : ITAL_OFF); a++; continue; }
         if (*a == '`') { a++; continue; } if (*a == '!' && a + 1 < z && a[1] == '[') { a++; continue; } if (*a == '[') { a++; continue; } if (*a == ']') { a++; if (a < z && *a == '(') { while (a < z && *a != ')') a++; if (a < z) a++; } continue; } if (*a == '\\' && a + 1 < z) a++; if ((uint8_t)*a >= 32) put_char(*a); a++;
      }
      if (bold) put_char(BOLD_OFF); if (ital) put_char(ITAL_OFF); open_ = !h; if (h) block_end();
   }
   block_end();
}
static int epub(const char *path)
{
   size_t n, m; char *x, *opf, *p, dir[400] = "", file[600], a[400]; int i, k; if (!zip_open(&bk.zip, path)) return 0; bk.zipped = 1;
   if ((i = zip_find(&bk.zip, "META-INF/container.xml")) < 0 || !(x = (char *)zip_load(&bk.zip, i, &n))) return 0;
   if (!(p = strstr(x, "<rootfile ")) || !attr(p + 1, x + n, "full-path", file, sizeof(file))) { free(x); return 0; } free(x);
   if ((i = zip_find(&bk.zip, file)) < 0 || !(opf = (char *)zip_load(&bk.zip, i, &n))) return 0;
   if ((p = strrchr(file, '/'))) snprintf(dir, sizeof(dir), "%.*s", (int)(p + 1 - file), file);
   if ((p = strstr(opf, "<dc:title")) && (p = strchr(p, '>'))) { char *q = strchr(p, '<'); if (q) snprintf(bk.name, sizeof(bk.name), "%.*s", (int)(q - p - 1), p + 1); }
   for (p = opf; (p = strstr(p, "itemref")); )      /* the spine: chapters in reading order */
   {
      char id[200], v[200], *t = p, *q = strchr(p, '>'); p += 7; if (!q || t[-1] == '/' ) continue; if (!attr(t, q, "idref", id, sizeof(id))) continue;
      for (t = opf; (t = strstr(t, "item ")); t++) { q = strchr(t, '>'); if (!q) break; if (attr(t + 1, q, "id", v, sizeof(v)) && !strcmp(v, id) && attr(t + 1, q, "href", a, sizeof(a))) { char d2[600]; path_join(file, sizeof(file), dir, a); if ((k = zip_find(&bk.zip, file)) >= 0 && (x = (char *)zip_load(&bk.zip, k, &m))) { snprintf(d2, sizeof(d2), "%s", file); if ((q = strrchr(d2, '/'))) q[1] = 0; else *d2 = 0; if (bk.nb && bk.b[bk.nb - 1].kind != B_PAGE) { block_end(); block(B_PAGE); } html(x, m, d2); free(x); } break; } }
   }
   free(opf); return bk.nb > 0;
}
static void pic_size(block_t *b)      /* from the first bytes of the file */
{
   size_t n, i; int k; uint8_t *d = zip_load(&bk.zip, b->pic, &n); b->w = b->h = 0; if (!d) return;
   if (n > 4 && d[0] == 0xff && d[1] == 0xd8) { for (i = 2; i + 9 < n && d[i] == 0xff; i += 2 + (d[i + 2] << 8 | d[i + 3])) if (d[i + 1] >= 0xc0 && d[i + 1] <= 0xc2) { b->h = d[i + 5] << 8 | d[i + 6]; b->w = d[i + 7] << 8 | d[i + 8]; break; } } else if (!stbi_info_from_memory(d, n, &b->w, &b->h, &k)) b->w = b->h = 0;
   free(d);
}
static int book_open(const char *path)
{
   size_t n; uint8_t *d; memset(&bk, 0, sizeof(bk)); title_of(path, bk.name, sizeof(bk.name)); if (in_list(path, "epub")) { if (!epub(path)) return 0; }
   else { char *t; if (!(d = file_load(path, 24 << 20, &n))) return 0; t = to_utf8(d, n, &n); if (in_list(path, "txt")) plain(t, n); else if (in_list(path, "md")) markdown(t, n); else html(t, n, ""); free(t); }
   if (!bk.nb) return 0; put_char(0); return 1;
}

/* ---- pages */
static int text_size = 22;
static int block_face(int kind, int style) { return kind == B_CODE ? MONO : kind == B_HEAD || kind == B_SUB ? SERIF_BOLD : style & 1 ? SERIF_BOLD : style & 2 ? SERIF_ITALIC : SERIF; }
static int block_px(int kind) { return kind == B_HEAD ? text_size * 7 / 5 : kind == B_SUB ? text_size * 6 / 5 : kind == B_CODE ? text_size * 4 / 5 : text_size; }
static int restyle(int style, int c) { return c == BOLD_ON ? style | 1 : c == BOLD_OFF ? style & ~1 : c == ITAL_ON ? style | 2 : style & ~2; }
static row_t *row_add(void) { if (bk.nr == bk.rroom) { void *q = realloc(bk.r, (bk.rroom = bk.rroom ? bk.rroom * 2 : 4096) * sizeof(row_t)); if (!q) exit(1); bk.r = q; } memset(&bk.r[bk.nr], 0, sizeof(row_t)); return &bk.r[bk.nr++]; }
static void page_begin(void) { if (bk.np == bk.proom) { void *q = realloc(bk.page, (bk.proom = bk.proom ? bk.proom * 2 : 512) * sizeof(int)); if (!q) exit(1); bk.page = q; } bk.page[bk.np++] = bk.nr; }
#define SIDE (page_up ? 26 : 60)
#define TOP 22
#define FOOT 34
static void lay_out(void)
{
   static uint16_t adv[FACES][0x500]; static int han[FACES], han_px[FACES]; int i, y = TOP, bottom = PH() - FOOT, full = PW() - 2 * SIDE, f, c, had = -1; bk.nr = bk.np = 0; page_begin();
   for (i = 0; i < bk.nb; i++)
   {
      block_t *b = &bk.b[i]; int px = block_px(b->kind), lh = px * 29 / 20, in = b->kind == B_QUOTE || b->kind == B_CODE ? text_size * 3 / 2 : b->kind == B_ITEM ? text_size * 5 / 4 : 0, wide = full - in - (b->kind == B_QUOTE ? in : 0), style = 0, first = b->kind == B_TEXT && had == B_TEXT ? text_size * 6 / 5 : 0, room; const char *s, *e;
      if (b->kind == B_PAGE) { if (y > TOP) { page_begin(); y = TOP; } had = -1; continue; } if (b->kind == B_RULE) { y += lh; had = -1; continue; }
      if (b->kind == B_PIC)
      {
         row_t *r; int w, h; float k; if (!b->w && !b->h) pic_size(b); if (b->w < 8 || b->h < 8) continue; k = (float)full / b->w; if (b->h * k > bottom - TOP) k = (float)(bottom - TOP) / b->h; if (k > 1.6f) k = 1.6f; w = (int)(b->w * k); h = (int)(b->h * k); if (y + h > bottom + 4 && y > TOP) { page_begin(); y = TOP; }
         r = row_add(); r->at = b->at; r->len = 0; r->x = (PW() - w) / 2; r->y = y; r->h = h; r->block = i; r->extra = w; y += h + 12; had = -1; continue;
      }
      if (b->kind == B_HEAD) { if (y > TOP) y += lh * 2 / 3; if (y + lh * 3 > bottom) { page_begin(); y = TOP; } } else if (b->kind == B_SUB) { if (y > TOP) y += lh / 2; if (y + lh * 3 > bottom) { page_begin(); y = TOP; } } else if (had != b->kind && had >= 0 && y > TOP) y += text_size / 2;
      for (s = bk.t + b->at, e = s + b->len; s < e; )
      {
         const char *start = s, *cut = NULL, *p = s, *after = NULL; int w = 0, cut_w = 0, spaces = 0, cut_spaces = 0, st = style, cut_st = style, forced = 0, begin = st; row_t *r; room = (wide - first) << 6;
         while (p < e)
         {
            const char *was = p; unsigned ch = utf8(&p); int a; if (ch < 6) { if (ch == NEWLINE) { forced = 1; cut = was; after = p; cut_w = w; cut_spaces = spaces; cut_st = st; break; } st = restyle(st, ch); continue; }
            f = block_face(b->kind, st); if (ch < 0x500) { static int size_of[FACES]; if (size_of[f] != px) { size_of[f] = px; memset(adv[f], 0xff, sizeof(adv[f])); } if (adv[f][ch] == 0xffff) adv[f][ch] = glyph(f, px, ch)->adv; a = adv[f][ch]; } else if (ch >= 0x4e00 && ch < 0xa000) { if (han_px[f] != px) { han_px[f] = px; han[f] = glyph(f, px, 0x4e00)->adv; } a = han[f]; } else a = glyph(f, px, ch)->adv;
            if (ch == ' ') { cut = was; after = p; cut_w = w; cut_spaces = spaces; cut_st = st; spaces++; }
            else if (w + a > room && w) break;
            w += a; if (ch == '-' || ch == 0x2014 || ch >= 0x2e80) { if (w <= room) { cut = after = p; cut_w = w; cut_spaces = spaces; cut_st = st; } }
         }
         if (p >= e && !forced && (w <= room || !cut)) { cut = after = e; cut_w = w; cut_spaces = spaces; cut_st = st; c = 1; } else c = forced;
         if (!cut) { utf8(&p); while (p > start + 1 && ((uint8_t)*--p & 0xc0) == 0x80) {} if (p <= start) p = start + 1; cut = after = p; cut_w = w; cut_spaces = 0; cut_st = st; }      /* one very long word */
         if (after <= start) { after = start; utf8(&after); cut = after; }
         if (y + lh > bottom) { page_begin(); y = TOP; }
         r = row_add(); r->at = (int)(start - bk.t); r->len = (int)(cut - start); r->x = SIDE + in + first; r->y = y + px * 21 / 20; r->h = lh; r->block = i; r->style = begin;
         if (b->kind == B_HEAD) { r->x = SIDE + (full - (cut_w >> 6)) / 2; if (r->x < SIDE) r->x = SIDE; } else if (!c && cut_spaces > 1 && (b->kind == B_TEXT || b->kind == B_QUOTE || b->kind == B_ITEM)) { int x = (room - cut_w) / cut_spaces; r->extra = x > px * 64 * 7 / 10 ? 0 : x; }
         y += lh; style = cut_st; s = after; first = 0; while (!forced && s < e && *s == ' ') s++;
      }
      had = b->kind; if (b->kind == B_HEAD) y += lh / 2; else if (b->kind == B_SUB || b->kind == B_CODE) y += lh / 4;
   }
   if (bk.np > 1 && bk.page[bk.np - 1] >= bk.nr) bk.np--;
}
static int page_of(int at) { int lo = 0, hi = bk.np - 1; while (lo < hi) { int m = (lo + hi + 1) / 2; if (bk.page[m] < bk.nr && bk.r[bk.page[m]].at <= at) lo = m; else hi = m - 1; } return lo; }
static void page_put(int n, uint16_t ink, uint16_t paper)
{
   int i, end = n + 1 < bk.np ? bk.page[n + 1] : bk.nr; page_fill(0, 0, PW(), PH(), paper);
   for (i = bk.page[n]; i < end; i++)
   {
      const row_t *r = &bk.r[i]; const block_t *b = &bk.b[r->block]; const char *s = bk.t + r->at, *e = s + r->len; int x = r->x << 6, px = block_px(b->kind), st = r->style;
      if (b->kind == B_PIC) { size_t k; pic_t p; uint8_t *d = zip_load(&bk.zip, b->pic, &k); if (d && pic_from(&p, d, k, (long)r->extra * r->h, 0)) { page_pic(&p, r->x, r->y, r->extra, r->h); pic_free(&p); } free(d); continue; }
      if (b->kind == B_ITEM && r->at == b->at) glyph_put(glyph(SERIF, px, 0x2022), r->x - text_size, r->y, ink);
      while (s < e) { unsigned c = utf8(&s); const glyph_t *g; if (c < 6) { st = restyle(st, c); continue; } g = glyph(block_face(b->kind, st), px, c); if (g->w) glyph_put(g, (x + 32) >> 6, r->y, ink); x += g->adv + (c == ' ' ? r->extra : 0); }
   }
}
