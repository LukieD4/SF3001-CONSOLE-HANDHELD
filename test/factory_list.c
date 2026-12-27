/* Runs only the list code of the factory's menu (InitFileinfo in rkgame v1.50) on the folder /c, then ends. Loaded into rkgame with LD_PRELOAD. */
#define _GNU_SOURCE
#include <stdio.h>
#include <string.h>
#include <stdlib.h>
#include <signal.h>
#include <unistd.h>
#include <ucontext.h>
static void fell(int n, siginfo_t *i, void *u) { ucontext_t *c = u; fprintf(stderr, "FELL at %llx, called from %llx, address %p\n", c->uc_mcontext.pc, c->uc_mcontext.gregs[31], i->si_addr); _exit(1); }
__attribute__((constructor)) static void run(void)
{
    char *(*init)(int *) = (void *)0x42eff0; int n = 0; if (!getenv("LIST")) return; struct sigaction a = { 0 }; a.sa_sigaction = fell; a.sa_flags = SA_SIGINFO; sigaction(SIGSEGV, &a, 0);
    strcpy((char *)0x11f2be8, "/c"); strcpy((char *)0x11f2fb0, "/c/cubegm/"); *(void **)0x52f3e8 = calloc(1, 1 << 18); /* its table of Chinese letters: left empty here, so those become blanks */ init(&n); fprintf(stderr, "LISTED %d bytes\n", n); fflush(NULL); _exit(0);
}
