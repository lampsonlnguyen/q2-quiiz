#ifndef Q2QUIZ_AUDIO_H
#define Q2QUIZ_AUDIO_H
#include <sys/types.h>
typedef struct {
    pid_t decoder, sink;
    unsigned requested_at, started_at, offset;
    int state; /* 0 idle, 1 waiting for ownership, 2 playing, 3 finished, -1 failed */
    char path[1024], volume[8], device[64];
} qz_audio;
int qz_audio_begin(qz_audio *a,const char *path,unsigned offset,unsigned now);
void qz_audio_tick(qz_audio *a,unsigned now);
void qz_audio_stop(qz_audio *a);
void qz_audio_volume(qz_audio *a,const char *arg);
#endif
