/* stands where the recorder is on the card and starts the real one in the emulator */
#include <unistd.h>
int main(int c, char **v) { char *a[10] = { "/qemu", "-cpu", "74Kf", "-E", "LD_LIBRARY_PATH=/lib", "/record.real", v[1], v[2], 0 }; (void)c; execv(a[0], a); return 9; }
