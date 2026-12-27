/* age_test.c : the names of port/front/age.h against tools/ratings.py. Reads names, writes keys. "level SYSTEM" writes the level instead */
#define _GNU_SOURCE
#include <ctype.h>
#include <errno.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#define CARD "/mnt/sdcard/"
#define HOME CARD "retroarch/"
#define MINE "/port/front/"
#pragma GCC diagnostic ignored "-Wunused-function"
#include "../port/front/age.h"

int main(int argc, char **argv) { char l[4000], k[600]; (void)age_picture; (void)age_over; (void)age_load; (void)age_file; while (fgets(l, sizeof(l), stdin)) { l[strcspn(l, "\n")] = 0; if (argc > 1) printf("%d %s\n", age_game(l, argv[1]), l); else { age_key(l, (int)strlen(l), k, sizeof(k)); puts(k); } } return 0; }
