/* LD_PRELOAD for rehearsals: programs started by the emulated console are emulated too, keeping their process names. */
#define _GNU_SOURCE
#include <dlfcn.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
extern char **environ;
int execve(const char *p, char *const v[], char *const e[]) {
   static int (*r)(const char *, char *const[], char *const[]); if (!r) r = dlsym(RTLD_NEXT, "execve"); if (access(p, F_OK)) return r(p, v, e);
   char q[256], *n[64]; int k = 0; const char *b = strrchr(v[0], '/') ? strrchr(v[0], '/') + 1 : v[0]; snprintf(q, sizeof q, "/q/%s", b); link("/qemu", q);
   n[k++] = q; n[k++] = "-cpu"; n[k++] = "74Kf"; if (!strcmp(b, "retroarch") || !strcmp(b, "front") || !strcmp(b, "media")) { n[k++] = "-E"; n[k++] = "LD_PRELOAD=/emuexec.so:/fakehw.so"; } n[k++] = "-0"; n[k++] = v[0]; n[k++] = (char *)p; for (int i = 1; v[i] && k < 63; i++) n[k++] = v[i]; n[k] = 0; return r(q, n, e); }
int execv(const char *p, char *const v[]) { return execve(p, v, environ); }
int execvp(const char *f, char *const v[]) { char b[256]; const char *d[] = {"/bin", "/usr/bin", "/sbin", "/usr/sbin"}; if (strchr(f, '/')) return execve(f, v, environ);
   for (int i = 0; i < 4; i++) { snprintf(b, sizeof b, "%s/%s", d[i], f); if (!access(b, F_OK)) return execve(b, v, environ); } return -1; }
int execl(const char *p, const char *a, ...) { char *v[64]; int k = 0; va_list l; va_start(l, a); for (v[k++] = (char *)a; k < 63 && (v[k] = va_arg(l, char *)); k++); va_end(l); if (!v[0]) { v[0] = (char *)p; v[1] = 0; } return execve(p, v, environ); }
int system(const char *c) { char b[512]; snprintf(b, sizeof b, "%s", c); extern int fork(void); extern int waitpid(int, int *, int); int s = 0, p = fork(); if (!p) { execl("/bin/sh", "sh", "-c", b, (char *)0); _exit(127); } waitpid(p, &s, 0); return s; }
