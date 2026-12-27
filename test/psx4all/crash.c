/* crash.c : where did it crash? Preloaded: prints the registers and which library the address is in */
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <ucontext.h>
#include <unistd.h>
static char alt[65536];
static void where(const char *n, unsigned long a) { FILE *f = fopen("/proc/self/maps", "r"); char l[300]; unsigned long s, e, o; char p[4][120]; fprintf(stderr, "%s %08lx", n, a); while (f && fgets(l, sizeof(l), f)) if (sscanf(l, "%lx-%lx %s %lx %s %s %s", &s, &e, p[0], &o, p[1], p[2], p[3]) >= 5 && a >= s && a < e) { l[strcspn(l, "\n")] = 0; fprintf(stderr, " = file offset %lx of %s", a - s + o, strrchr(l, ' ')); } fputc('\n', stderr); if (f) fclose(f); }
static void hit(int s, siginfo_t *i, void *c)
{
   ucontext_t *u = c; int k; unsigned long pc = u->uc_mcontext.pc; signal(SIGSEGV, SIG_DFL); signal(SIGBUS, SIG_DFL); signal(SIGILL, SIG_DFL); fprintf(stderr, "[crash] signal %d at address %p\n", s, i->si_addr); where("pc", pc); where("ra", u->uc_mcontext.gregs[31]);
   for (k = 0; k < 32; k++) fprintf(stderr, "r%d=%08lx%c", k, (unsigned long)u->uc_mcontext.gregs[k], k % 8 == 7 ? '\n' : ' ');
   for (k = -6; k < 6; k++) fprintf(stderr, "%s%08x", k ? " " : " >", ((unsigned *)pc)[k]);
   fputc('\n', stderr); for (k = 0; k < 40; k++) { unsigned long v = ((unsigned long *)u->uc_mcontext.gregs[29])[k]; if (v > 0x60000000) where("  stack", v); } _exit(9);
}
__attribute__((constructor)) static void on(void) { stack_t t = { .ss_sp = alt, .ss_size = sizeof(alt) }; struct sigaction a; sigaltstack(&t, NULL); memset(&a, 0, sizeof(a)); a.sa_sigaction = hit; a.sa_flags = SA_SIGINFO | SA_ONSTACK; sigaction(SIGSEGV, &a, NULL); sigaction(SIGBUS, &a, NULL); sigaction(SIGILL, &a, NULL); sigaction(SIGFPE, &a, NULL); sigaction(SIGABRT, &a, NULL); }
