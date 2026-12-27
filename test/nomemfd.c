/* LD_PRELOAD: pretend the kernel has no memfd_create, as the SF3000's 4.4 kernel may not */
#define _GNU_SOURCE
#include <errno.h>
#include <stdarg.h>
#include <stdio.h>
#include <sys/syscall.h>
#include <dlfcn.h>
long syscall(long n, ...) { static long (*r)(long, ...); long a[6]; va_list v; va_start(v, n); for (int i = 0; i < 6; i++) a[i] = va_arg(v, long); va_end(v);
   if (n == SYS_memfd_create) { fprintf(stderr, "[test] memfd_create refused\n"); errno = ENOSYS; return -1; }
   if (!r) r = dlsym(RTLD_NEXT, "syscall"); return r(n, a[0], a[1], a[2], a[3], a[4], a[5]); }
