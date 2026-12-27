/* stands in for /sbin/reboot: notes how it was called; as "refuse" it gives up like a console that will not restart */
#include <stdio.h>
#include <unistd.h>
int main(int n, char **v) { FILE *f = fopen("/tmp/reboots", "a"); for (int i = 0; i < n; i++) fprintf(f, "%s ", v[i]); fprintf(f, "\n"); fclose(f);
   if (!access("/tmp/refuse", F_OK)) return 1; fclose(fopen("/tmp/test_done", "w")); for (;;) pause(); }
