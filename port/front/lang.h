/* lang.h : the languages. menu/lang.txt holds every text in every language, in the same order (port/lang/make.py). English is what stands in the program; tr() finds it in the list and gives the chosen language's.
 * The drawing steps call tr() themselves. Names of games, songs and files are drawn with text_raw set, so that a song called "Stop" stays that. Our own code. */
static struct { char code[4], name[40]; long at, len; } langs[32]; static int nlangs, lang_now;      /* 0: English */
static struct { char *en, *to; const char *key[600], *val[600]; int n; uint16_t slot[2048]; } words; static int text_raw;
static uint32_t lang_hash(const char *s) { uint32_t h = 2166136261u; while (*s) h = (h ^ (uint8_t)*s++) * 16777619u; return (h ^ h >> 15) & 2047; }
static int lang_put(const char *k, const char *v) { uint32_t h; if (words.n >= 599) return 0; for (h = lang_hash(k); words.slot[h]; h = (h + 1) & 2047) {} words.key[++words.n] = k; words.val[words.n] = v; words.slot[h] = words.n; return 1; }
static const char *lang_get(const char *s) { uint32_t h; for (h = lang_hash(s); words.slot[h]; h = (h + 1) & 2047) if (!strcmp(words.key[words.slot[h]], s)) return words.val[words.slot[h]]; return NULL; }
static const char *tr(const char *s)      /* also a line of hints: "A  Open      B  Back", part by part */
{
   static int made; const char *v, *p; char b[400], w[120]; size_t n = 0; int hit = 0; if (!lang_now || !*s) return s;
   if ((v = lang_get(s))) return v;
   if (!strstr(s, "  ") || strlen(s) > 250) return s;
   for (p = s; *p; )
   {
      size_t k = strspn(p, " "), i; if (n + k > 390) return s; memcpy(b + n, p, k); n += k; p += k; for (i = 0; p[i] && !(p[i] == ' ' && p[i + 1] == ' '); i++) {} if (i >= sizeof(w)) return s;
      memcpy(w, p, i); w[i] = 0; p += i; if ((v = lang_get(w))) hit = 1; else v = w; k = strlen(v); if (n + k > 390) return s; memcpy(b + n, v, k); n += k;
   }
   b[n] = 0; if (!hit || made > 200) return s; made++; { char *k = strdup(s), *t = strdup(b); return k && t && lang_put(k, t) ? t : s; }
}
#define T(s) tr(s)
static char *lang_part(int i) { FILE *h = fopen(MINE "lang.txt", "r"); char *b; if (!h) return NULL; if ((b = malloc(langs[i].len + 1))) { if (fseek(h, langs[i].at, SEEK_SET) || fread(b, langs[i].len, 1, h) != 1) { free(b); b = NULL; } else b[langs[i].len] = 0; } fclose(h); return b; }
static void lang_list(void)
{
   char l[64]; FILE *h; if (nlangs || !(h = fopen(MINE "lang.txt", "r"))) return;
   while (nlangs < 32 && fread(l, 60, 1, h) == 1) { char *p; l[60] = 0; if (sscanf(l, "%3s\t%ld\t%ld\t", langs[nlangs].code, &langs[nlangs].at, &langs[nlangs].len) != 3 || !(p = strrchr(l, '\t'))) break; snprintf(langs[nlangs].name, 40, "%s", p + 1); for (p = langs[nlangs].name + strlen(langs[nlangs].name); p > langs[nlangs].name && (uint8_t)p[-1] <= ' '; ) *--p = 0; nlangs++; if (nlangs * 60L >= langs[0].at) break; }
   fclose(h);
}
static int lang_find(const char *code) { int i; lang_list(); for (i = 0; i < nlangs; i++) if (!strcmp(langs[i].code, code)) return i; return 0; }
static void lang_use(int i)      /* the old texts are not given back: something may still point at them */
{
   char *e, *t, *a, *b; lang_now = 0; memset(words.slot, 0, sizeof(words.slot)); words.n = 0; words.to = NULL; if (i < 1 || i >= nlangs) return;
   if (!words.en && !(words.en = lang_part(0))) return; if (!(t = lang_part(i))) return; words.to = strdup(t); e = strdup(words.en);
   for (a = e, b = t; a && b && *a && *b; ) { char *x = strchr(a, '\n'), *y = strchr(b, '\n'); if (!x || !y) break; *x = *y = 0; lang_put(a, b); a = x + 1; b = y + 1; }
   lang_now = i; fprintf(stderr, "[front] language %s, %d texts\n", langs[i].code, words.n);
}
static const char *lang_code(void) { return nlangs ? langs[lang_now].code : "en"; }
/* Hebrew runs from right to left: a line is turned round for the screen, except for numbers and Latin words in it */
static int is_hebrew(const char *s) { while (*s) { if (((uint8_t)*s == 0xd6 && (uint8_t)s[1] >= 0x90) || (uint8_t)*s == 0xd7) return 1; s++; } return 0; }
static const char *lang_turn(const char *s)
{
   static char out[700]; struct { short at; uint8_t len, kind; } c[600]; int n = 0, i, k, o = 0; if (!is_hebrew(s)) return s;
   for (i = 0; s[i] && n < 600 && i < 680; n++) { uint8_t u = s[i]; k = u >= 0xf0 ? 4 : u >= 0xe0 ? 3 : u >= 0xc0 ? 2 : 1; c[n].at = i; c[n].len = k; c[n].kind = u == 0xd6 || u == 0xd7 ? 1 : isalnum(u) || u >= 0xc0 ? 2 : 0; i += k; }
   for (i = 0; i < n; i++) if (!c[i].kind) { int a = i, b = i, l, r, br = 0; while (b < n && !c[b].kind) { br |= s[c[b].at] == '(' || s[c[b].at] == ')'; b++; } l = a ? c[a - 1].kind : 1; r = b < n ? c[b].kind : 1; for (k = a; k < b; k++) c[k].kind = l == 2 && r == 2 && !br ? 2 : 1; if (l == 2 && s[c[a].at] == '%') c[a].kind = 2; i = b - 1; }      /* spaces and points go with their neighbours */
   for (i = n; i > 0; )
   {
      int a = i; if (c[i - 1].kind == 2) { while (a > 0 && c[a - 1].kind == 2) a--; for (k = a; k < i; k++) { memcpy(out + o, s + c[k].at, c[k].len); o += c[k].len; } i = a; }
      else { i--; if (c[i].len == 1) { char x = s[c[i].at]; out[o++] = x == '(' ? ')' : x == ')' ? '(' : x == '>' ? '<' : x == '<' ? '>' : x; } else { memcpy(out + o, s + c[i].at, c[i].len); o += c[i].len; } }
   }
   out[o] = 0; return out;
}
