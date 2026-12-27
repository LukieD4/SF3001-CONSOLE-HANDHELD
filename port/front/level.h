/* level.h : what a file counts as by itself, from its name or from inside: 0 safe, 1 questionable, 2 explicit, -1 not known.
 * Shared by the console (age.h) and the PC app (pc/src/level.cpp), so that both always say the same. Our own code. C that is also C++.
 * PDFs have their rating among their keywords (rating:explicit). Any other file is explicit when its name, folder or title says 18+, 18 plus, adult only or nsfw.
 * Needs before it: level_open(path), a file opened for reading, and RATINGS, the path of the list of game ratings (tools/ratings.py) */
static char *rate_text, **rate_line; static struct { char name[32]; int from, to; } rate_sys[16]; static int rate_systems = -1;
static int lock_marked(const char *s)      /* does a name say it? */
{
   char b[1000]; const char *p; int n = 0; while (*s && n < 998) { int c = tolower((uint8_t)*s++); if (c == '_' || c == '-') c = ' '; if (c == ' ' && n && b[n - 1] == ' ') continue; b[n++] = c; } b[n] = 0;
   if (strstr(b, "nsfw") || strstr(b, "adult only") || strstr(b, "adults only")) return 1;
   for (p = b; (p = strstr(p, "18")); p += 2) { const char *q = p + 2; if (p > b && (isdigit((uint8_t)p[-1]) || p[-1] == '.')) continue; if (*q == ' ') q++; if (*q == '+' || (!strncmp(q, "plus", 4) && !isalpha((uint8_t)q[4]))) return 1; }
   return 0;
}
static void rate_load(void)      /* the whole list once, about 200 KB */
{
   FILE *h; long n; char *p; int k = 0, room = 0; if (rate_systems >= 0) return; rate_systems = 0;
   if (!(h = level_open(RATINGS))) { fprintf(stderr, "[front] no list of ratings\n"); return; }
   fseek(h, 0, SEEK_END); n = ftell(h); rewind(h); if (n > 0 && n < 4 << 20 && (rate_text = (char *)malloc(n + 1))) { n = (long)fread(rate_text, 1, n, h); rate_text[n] = 0; for (p = rate_text; *p; p++) room += *p == '\n'; if (!(rate_line = (char **)malloc((room + 1) * sizeof(char *)))) rate_text[0] = 0; } fclose(h); if (!rate_text) return;
   for (p = rate_text; *p; )
   {
      char *e = p + strcspn(p, "\n"), *next = e + (*e == '\n'); *e = 0; if (e > p && e[-1] == '\r') e[-1] = 0;
      if (*p == '[' && rate_systems < 16) { snprintf(rate_sys[rate_systems].name, 32, "%.*s", (int)strcspn(p + 1, "]"), p + 1); rate_sys[rate_systems].from = rate_sys[rate_systems].to = k; rate_systems++; }
      else if (*p && *p != '#' && rate_systems) { rate_line[k++] = p; rate_sys[rate_systems - 1].to = k; }
      p = next;
   }
}
/* a name as in the list: small letters and digits only, without "the", a region, a disc. tools/ratings.py does exactly the same */
static void age_key(const char *s, int n, char *to, int most)
{
   static const char latin[] = "aaaaaaaceeeeiiiidnooooo ouuuuytsaaaaaaaceeeeiiiidnooooo ouuuuyty"; static const char *const roman[] = { "ii", "iii", "iv", "v", "vi", "vii", "viii", "ix" };
   char b[600], *t[80]; int k = 0, i, m = 0; size_t z; for (i = 1; i < n; i++) if (s[i] == '(' || s[i] == '[') n = i;
   for (i = 0; i < n && k < (int)sizeof(b) - 2; i++)
   {
      uint8_t c = s[i]; unsigned u; if (c < 128) { if (c == '\'') continue; b[k++] = isalnum(c) ? tolower(c) : ' '; continue; }
      if ((c & 0xe0) == 0xc0 && i + 1 < n) { u = (c & 31) << 6 | (s[++i] & 63); if (u >= 0xc0 && u < 0x100) b[k++] = latin[u - 0xc0]; else if (u == 0x14c || u == 0x14d) b[k++] = 'o'; else if (u == 0x16a || u == 0x16b) b[k++] = 'u'; }
   }
   b[k] = 0; { char *p = b, *w; while (m < 80) { while (*p == ' ') p++; if (!*p) break; w = p; while (*p && *p != ' ') p++; if (*p) *p++ = 0; if (strcmp(w, "the") && strcmp(w, "and") && strcmp(w, "a") && strcmp(w, "an")) t[m++] = w; } }
   for (i = 0; i < m; i++) { size_t r; static char digit[8][2]; for (r = 0; r < 8; r++) if (!strcmp(t[i], roman[r])) { digit[r][0] = '2' + (int)r; t[i] = digit[r]; break; } }
   while (m > 1)
   {
      const char *w = t[m - 1]; static const char *const last[] = { "usa", "europe", "japan", "pal", "ntsc", "us", "eu" }; int cut = 0; for (i = 0; i < 7; i++) cut |= !strcmp(w, last[i]);
      z = strlen(w); if (z > 2 && isdigit((uint8_t)w[z - 1]) && ((z == 5 && (!strncmp(w, "disc", 4) || !strncmp(w, "disk", 4))) || (z == 3 && !strncmp(w, "cd", 2)))) cut = 1;
      if (cut) m--; else if (m > 2 && z == 1 && isdigit((uint8_t)*w) && (!strcmp(t[m - 2], "disc") || !strcmp(t[m - 2], "disk") || !strcmp(t[m - 2], "cd"))) m -= 2; else break;
   }
   if (m > 1 && !strcmp(t[m - 1], "1")) m--;
   for (*to = 0, k = i = 0; i < m; i++) { z = strlen(t[i]); if (k + (int)z >= most) break; memcpy(to + k, t[i], z + 1); k += (int)z; }
}
static int rate_find(const char *key, const char *sys)      /* sys NULL: any console, the strictest */
{
   int i, best = -1; size_t z = strlen(key); if (z < 2) return -1; rate_load();
   for (i = 0; i < rate_systems; i++)
   {
      int a = rate_sys[i].from, b = rate_sys[i].to; if (sys && strcmp(sys, rate_sys[i].name)) continue;
      while (a < b) { int m = (a + b) / 2, r = strncmp(key, rate_line[m], z); if (!r && rate_line[m][z] != ' ') r = -1; if (!r) { int v = rate_line[m][z + 1] - '0'; if (v > best && v <= 2) best = v; break; } if (r < 0) b = m; else a = m + 1; }
   }
   return best;
}
static int age_name(const char *s, int n, const char *sys)
{
   char k[600]; int v, i; age_key(s, n, k, sizeof(k)); if ((v = rate_find(k, sys)) >= 0) return v;
   for (i = 1; i < n; i++) if (s[i] == ':' || (i + 2 < n && !strncmp(s + i, " - ", 3))) { age_key(s, i, k, sizeof(k)); v = rate_find(k, sys); return v > 0 ? v : -1; }      /* a second title the list does not have: the first one may only make it stricter */
   return -1;
}
static int age_picture(const char *path)      /* a screenshot or a recording: "Silent Hill (Europe) 2026-12-26 20.31.05.png" */
{
   const char *f = strrchr(path, '/') + 1, *p; for (p = f; *p; p++) if (*p == ' ' && isdigit((uint8_t)p[1]) && isdigit((uint8_t)p[2]) && isdigit((uint8_t)p[3]) && isdigit((uint8_t)p[4]) && p[5] == '-' && isdigit((uint8_t)p[6])) break;
   return p > f ? age_name(f, (int)(p - f), NULL) : -1;
}
static int lock_word(const char *b, const char *key, char *to, int most)      /* the text after a key of the PDF's description: (text) or <hex> */
{
   const char *p = strstr(b, key); int n = 0, deep = 0; *to = 0; if (!p) return 0; p += strlen(key); while (*p == ' ' || *p == '\n' || *p == '\r') p++;
   if (*p == '(') for (p++; *p && n < most - 1; p++) { if (*p == '\\' && p[1]) p++; else if (*p == '(') deep++; else if (*p == ')' && !deep--) break; to[n++] = *p; }
   else if (*p == '<') { unsigned v; for (p++; isxdigit((uint8_t)*p) && isxdigit((uint8_t)p[1]) && n < most - 1; p += 2) if (sscanf(p, "%2x", &v) == 1 && v && v < 0xfe) to[n++] = v; }      /* two bytes a letter: the empty halves are left out */
   to[n] = 0; return n;
}
static int piece(FILE *h, char *to, int n, long at) { return at < 0 || fseek(h, at, SEEK_SET) ? -1 : (int)fread(to, 1, n, h); }
static int lock_pdf(const char *path, char *title, int most)      /* the level, -1 none. Reads three small pieces of the file */
{
   static char b[24577]; FILE *d = level_open(path); int n, i, rated = -1; long at, info = 0, end; char *p, *q, w[600]; unsigned long first, many; *title = 0; if (!d) return -1; setvbuf(d, NULL, _IONBF, 0);
   end = fseek(d, 0, SEEK_END) ? 0 : ftell(d); if (end < 100 || (n = piece(d, b, 1024, end > 1024 ? end - 1024 : 0)) < 60) goto out;
   for (i = 0; i < n; i++) if (!b[i]) b[i] = ' '; b[n] = 0; for (p = NULL, q = b; (q = strstr(q, "startxref")); q++) p = q; if (!p || !(q = strstr(b, "/Info"))) goto out; at = strtol(p + 9, NULL, 10); info = strtol(q + 5, NULL, 10);
   if (at < 9 || info < 1 || (n = piece(d, b, 64, at)) < 40) goto out; b[n] = 0; if (strncmp(b, "xref", 4)) goto out;
   first = strtoul(b + 4, &p, 10); many = strtoul(p, &p, 10); while (*p == ' ' || *p == '\r' || *p == '\n') p++; if (first || (unsigned long)info >= many) goto out;
   if (piece(d, w, 20, at + (p - b) + info * 20) != 20) goto out; w[10] = 0; if ((n = piece(d, b, sizeof(b) - 1, strtol(w, NULL, 10))) < 20) goto out;
   for (i = 0; i < n; i++) if (!b[i]) b[i] = ' '; b[n] = 0; if (strtol(b, NULL, 10) != info) goto out; if ((p = strstr(b, "endobj"))) *p = 0;
   lock_word(b, "/Title", title, most); if (lock_word(b, "/Keywords", w, sizeof(w))) rated = strcasestr(w, "rating:explicit") ? 2 : strcasestr(w, "rating:questionable") ? 1 : strcasestr(w, "rating:") ? 0 : -1;
out:
   fclose(d); return rated;
}
/* rel: the path from the top of the card, with slashes. Screenshots and recordings follow the game they are named after */
static int level_own(const char *path, const char *rel)
{
   char t[400] = ""; const char *e = strrchr(rel, '.'); int r; if (e && !strcasecmp(e, ".pdf") && (r = lock_pdf(path, t, sizeof(t))) >= 0) return r;
   if (lock_marked(rel) || lock_marked(t)) return 2;
   return strncmp(rel, "retroarch/screenshots/", 22) && strncmp(rel, "retroarch/recordings/", 21) ? -1 : age_picture(rel);
}
