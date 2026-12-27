/* a recorder that only waits: CODE in /code, ends by itself after /secs seconds */
#include <signal.h>
#include <stdio.h>
#include <unistd.h>
static volatile int stop; static void s(int x) { (void)x; stop = 1; }
static void where(int x) { if (x == SIGUSR1) { if (write(2, "[stub] now the menu\n", 20)) {} } else if (write(2, "[stub] now a game\n", 18)) {} }
static int num(const char *p, int d) { FILE *h = fopen(p, "r"); if (h) { if (fscanf(h, "%d", &d) != 1) d = 0; fclose(h); } return d; }
int main(int c, char **v) { int i, n = num("/secs", 1000); FILE *h; signal(SIGTERM, s); signal(SIGUSR1, where); signal(SIGUSR2, where); fprintf(stderr, "[stub] %s %s\n", v[1], v[2]); if ((h = fopen(v[1], "w"))) fclose(h); for (i = 0; i < n * 20 && !stop; i++) usleep(50000); usleep(300000); if (!stop) unlink("/secs"); return stop && num("/code", 0) == 7 ? 0 : num("/code", 0); }
