/* stands in for the console's film player: says what it is told, keeps time, sends the usual messages. FAKE_FILM: ok, novideo, noaudio, broken, silent */
#define _GNU_SOURCE
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <pthread.h>
#include <time.h>
#include <unistd.h>
#include <sys/msg.h>
#include <hcuapi/dis.h>
#include <ffplayer.h>
static HCPlayerInitArgs a; static double base, since; static int held = 1, alive; static const double len = 5400;
static double t(void) { struct timespec s; clock_gettime(CLOCK_MONOTONIC, &s); return s.tv_sec + s.tv_nsec / 1e9; }
static double pos(void) { double p = base + (held ? 0 : t() - since); return p > len ? len : p; }
static void say(int type, int val) { HCPlayerMsg m; memset(&m, 0, sizeof(m)); m.type = type; m.val = val; msgsnd(a.msg_id, &m, sizeof(m) - sizeof(long), 0); }
int hcplayer_init(HCPlayerLogLevel l) { fprintf(stderr, "[player] init %d\n", l); return 0; }
static void *life(void *x)
{
   const char *k = getenv("FAKE_FILM"); if (!k) k = "ok"; usleep(700000); if (!strcmp(k, "silent")) return x; if (!strcmp(k, "broken")) { say(HCPLAYER_MSG_OPEN_FILE_FAILED, 0); return x; }
   if (!strcmp(k, "novideo")) { say(HCPLAYER_MSG_UNSUPPORT_ALL_VIDEO, 0); return x; } if (!strcmp(k, "noaudio")) say(HCPLAYER_MSG_UNSUPPORT_ALL_AUDIO, 0);
   say(HCPLAYER_MSG_STATE_READY, 0); usleep(200000); say(HCPLAYER_MSG_FIRST_VIDEO_FRAME_SHOWED, 0); while (alive) { usleep(50000); if (pos() >= len) { say(HCPLAYER_MSG_STATE_EOS, 0); break; } } return x;
}
void *hcplayer_create(HCPlayerInitArgs *p) { a = *p; fprintf(stderr, "[player] create %s sync %d rotate %d/%d start %ld\n", a.uri, a.sync_type, a.rotate_enable, a.rotate_type, (long)a.start_time); base = a.start_time / 1000.; return &a; }
void hcplayer_play(void *p) { pthread_t h; since = t(); held = 0; alive = 1; pthread_create(&h, NULL, life, NULL); fprintf(stderr, "[player] play\n"); }
void hcplayer_pause(void *p) { base = pos(); held = 1; fprintf(stderr, "[player] pause\n"); }
void hcplayer_resume(void *p) { since = t(); held = 0; fprintf(stderr, "[player] resume\n"); }
void hcplayer_stop2(void *p, bool c, bool b) { alive = 0; fprintf(stderr, "[player] stop close %d black %d\n", c, b); }
int hcplayer_seek(void *p, int64_t ms) { base = ms / 1000.; since = t(); held = 0; fprintf(stderr, "[player] seek %lld\n", (long long)ms); return 0; }
int64_t hcplayer_get_duration(void *p) { return len * 1000; }
int64_t hcplayer_get_position(void *p) { return pos() * 1000; }
int hcplayer_set_display_rect(void *p, struct vdec_dis_rect *r) { fprintf(stderr, "[player] rect %d,%d %dx%d\n", r->dst_rect.x, r->dst_rect.y, r->dst_rect.w, r->dst_rect.h); return 0; }
int hcplayer_change_rotate_type(void *p, rotate_type_e r) { fprintf(stderr, "[player] rotate %d\n", r); return 0; }
int hcplayer_get_cur_video_stream_info(void *p, HCPlayerVideoInfo *i) { memset(i, 0, sizeof(*i)); i->width = 1280; i->height = 534; i->frame_rate = 24; return 0; }
int hcplayer_get_audio_streams_count(void *p) { return 2; }
int hcplayer_change_audio_track(void *p, int n) { fprintf(stderr, "[player] track %d\n", n); return 0; }
