/* lists.h : which files on the card belong to which media page. Shared by the menu and the media program. */
typedef struct { const char *kind, *name, *dirs[5], *ext; } kind_t;
static const kind_t kinds[] = {
   { "shots",  "Screenshots", { HOME "screenshots" }, "png jpg jpeg bmp" },
   { "photos", "Photos",      { CARD "Photos", CARD "Photo", CARD "Pictures" }, "jpg jpeg png bmp gif" },
   { "recs",   "Recordings",  { HOME "recordings" }, "avi" },
   { "music",  "Music",       { CARD "Music" }, "mp3 flac ogg wav m4a aac" },
   { "movie",  "Movies",      { CARD "Movies", CARD "Movie", CARD "Videos", CARD "Video" }, "mp4 mkv avi mov m4v ts mpg mpeg webm flv 3gp vob m2ts" },
   { "book",   "Books",       { CARD "Books", CARD "Book", CARD "Ebooks", CARD "Ebook" }, "epub pdf txt html htm fb2 md" } };
#define KINDS (int)(sizeof(kinds) / sizeof(*kinds))
typedef struct { char *path; long when; uint32_t size; } file_t;
typedef struct { file_t *f; int n, room; } files_t;
#define MOST_FILES 4000
static const kind_t *kind_find(const char *k) { int i; for (i = 0; i < KINDS; i++) if (!strcmp(kinds[i].kind, k)) return &kinds[i]; return NULL; }
static int in_list(const char *file, const char *list) { const char *d = strrchr(file, '.'); size_t l; if (!d || !(l = strlen(++d))) return 0; while (*list) { size_t k = strcspn(list, " "); if (k == l && !strncasecmp(list, d, k)) return 1; list += k; list += strspn(list, " "); } return 0; }
static void files_scan(files_t *l, const char *dir, const char *ext, int deep, int dates)
{
   DIR *d = opendir(dir); struct dirent *e; if (!d) return;
   while (l->n < MOST_FILES && (e = readdir(d)))
   {
      char p[900]; struct stat s; if (*e->d_name == '.' || snprintf(p, sizeof(p), "%s/%s", dir, e->d_name) >= (int)sizeof(p) || strpbrk(p, "\n\t")) continue;
      if (e->d_type != DT_DIR && in_list(e->d_name, ext))
      {
         if (l->n == l->room) { void *q = realloc(l->f, (l->room = l->room ? l->room * 2 : 64) * sizeof(file_t)); if (!q) break; l->f = q; }
         l->f[l->n].when = 0; l->f[l->n].size = 0; if (dates && !stat(p, &s)) { l->f[l->n].when = (long)s.st_mtime; l->f[l->n].size = (uint32_t)s.st_size; } if ((l->f[l->n].path = strdup(p))) l->n++;
      }
      else if (deep && e->d_type != DT_REG && !stat(p, &s) && S_ISDIR(s.st_mode)) files_scan(l, p, ext, deep - 1, dates);
   }
   closedir(d);
}
static int path_cmp(const char *a, const char *b)      /* "track 9" before "track 10" */
{
   for (;; a++, b++)
   {
      if (isdigit((uint8_t)*a) && isdigit((uint8_t)*b)) { char *x, *y; unsigned long i = strtoul(a, &x, 10), j = strtoul(b, &y, 10); if (i != j) return i < j ? -1 : 1; a = x; b = y; }
      { int i = tolower((uint8_t)*a), j = tolower((uint8_t)*b); if (i == '/') i = 1; if (j == '/') j = 1; if (i != j) return i - j; if (!*a) return 0; }
   }
}
static int by_path(const void *a, const void *b) { return path_cmp(((const file_t *)a)->path, ((const file_t *)b)->path); }
static int by_date(const void *a, const void *b) { const file_t *x = a, *y = b; return x->when != y->when ? x->when < y->when ? 1 : -1 : -path_cmp(x->path, y->path); }
static void files_of(files_t *l, const kind_t *k)
{
   int i, dates = k < kinds + 3; memset(l, 0, sizeof(*l)); for (i = 0; i < 5 && k->dirs[i]; i++) files_scan(l, k->dirs[i], k->ext, 3, dates);
   if (l->n) qsort(l->f, l->n, sizeof(file_t), dates ? by_date : by_path);
}
