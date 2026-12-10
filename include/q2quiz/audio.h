#ifndef Q2QUIZ_AUDIO_H
#define Q2QUIZ_AUDIO_H
#include <sys/types.h>
typedef enum { QZ_CUE_NONE, QZ_CUE_RIGHT, QZ_CUE_WRONG, QZ_CUE_TICK, QZ_CUE_STREAK, QZ_CUE_FINISH, QZ_CUE_START, QZ_CUE_TIMEOUT, QZ_CUE_HANDOFF, QZ_CUE_GAMEOVER, QZ_CUE_PERFECT, QZ_CUE_THEME, QZ_CUE_COUNT } qz_cue;
typedef struct {
    pid_t decoder, sink;
    unsigned requested_at, started_at, offset;
    qz_cue cue;
    int state; /* 0 idle, 1 waiting for ownership, 2 playing, 3 finished, -1 failed */
    char path[1024], volume[8], device[64];
} qz_audio;
int qz_audio_begin(qz_audio *a,const char *path,unsigned offset,unsigned now);
int qz_audio_cue(qz_audio *a,qz_cue cue,unsigned now);
/* Generate bounded stereo PCM frames; returns 0 at the cue/loop boundary.
 * QZ_CUE_THEME is a quiet original loop; the player repeats it until stopped. */
unsigned qz_cue_pcm(qz_cue cue,unsigned offset,short *pcm,unsigned frames);
void qz_audio_tick(qz_audio *a,unsigned now);
void qz_audio_stop(qz_audio *a);
void qz_audio_volume(qz_audio *a,const char *arg);
#endif
