/* simple.h : names as the floating messages can show them; for the menu, the media programs and the message service */
static unsigned next_char(const char **s)      /* UTF-8 in, a letter the font has out */
{
   const uint8_t *p = (const uint8_t *)*s; unsigned c = *p++;
   if (c >= 0xc0) { int n = c >= 0xf0 ? 3 : c >= 0xe0 ? 2 : 1; c &= 0x3f >> n; while (n-- && (*p & 0xc0) == 0x80) c = c << 6 | (*p++ & 0x3f); }
   *s = (const char *)p; if (c == 0x2019) c = '\''; if (c == 0x2013 || c == 0x2014) c = '-';
   return c < 32 || (c > 126 && c < 160) ? '?' : c;
}
static const char *simple(const char *s)      /* the messages' letters have no accents, and | separates their parts. Other scripts: one ? for each run of letters */
{
   static char b[96]; int n = 0; static const char to[] = "AAAAAAACEEEEIIIIDNOOOOOxOUUUUYTsaaaaaaaceeeeiiiidnooooo/ouuuuyty";
   while (*s && n < 94) { unsigned c = next_char(&s); if (c > 255) { if (n && b[n - 1] == '?') continue; c = '?'; } b[n++] = c == '|' ? '/' : c < 127 ? c : c >= 0xc0 ? (unsigned char)to[c - 0xc0] : ' '; }
   b[n] = 0; return b;
}
