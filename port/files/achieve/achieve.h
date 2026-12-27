/* see achieve.c */
#include <stddef.h>
void achieve_open(const char *path, const void *memory, size_t n, const char *folder, void (*log)(const char *f, ...)); void achieve_frame(void); void achieve_reset(void); void achieve_jumped(void); void achieve_close(void);
size_t achieve_size(void); int achieve_save(void *b, size_t n); int achieve_load(const void *b, size_t n);
void achieve_game(const char *path, const void *memory, size_t n);
