#ifndef Q2QUIZ_AUDIO_H
#define Q2QUIZ_AUDIO_H
#include <sys/types.h>
#include <pthread.h>
#include <stdatomic.h>
/* Effects play on one channel (a new one replaces the last), CLICK and KEY
 * on a second so wheel clicks never cut a jingle. THEME is a quiet loop. */
typedef enum { QZ_CUE_NONE, QZ_CUE_RIGHT, QZ_CUE_WRONG, QZ_CUE_TICK, QZ_CUE_STREAK, QZ_CUE_FINISH, QZ_CUE_START, QZ_CUE_TIMEOUT, QZ_CUE_HANDOFF, QZ_CUE_GAMEOVER, QZ_CUE_PERFECT, QZ_CUE_CLICK, QZ_CUE_KEY, QZ_CUE_THEME, QZ_CUE_COUNT } qz_cue;
/* Clip states: 0 none, 1 starting, 2 playing, 3 finished, -1 failed. */
typedef struct {
    pid_t sink, decoder;
    int state; /* 0 idle, 1 waiting for ownership, 2 streaming, -1 failed */
    unsigned requested_at, started_at, retry_at, clip_at, effect_at;
    char path[1024], volume[8], device[64];
    unsigned offset;
    int sink_fd, thread_on, clip_pending;
    pthread_t thread;
    pthread_mutex_t lock;
    /* Shared with the mixer thread under lock. */
    int clip_fd, effect, click, theme;
    unsigned effect_seq, click_seq;
    atomic_int run, sink_dead, clip_state;
} qz_audio;
void qz_audio_init(qz_audio *a);
/* Take the sound from the firmware (audio2) and keep one stream open. */
int qz_audio_hold(qz_audio *a,unsigned now);
/* Close the stream and give the sound back to the music. */
void qz_audio_stop(qz_audio *a);
void qz_audio_tick(qz_audio *a,unsigned now);
int qz_audio_cue(qz_audio *a,qz_cue cue,unsigned now);
void qz_audio_theme(qz_audio *a,int on);
/* Play the first ten seconds of a song from offset, mixed into the stream. */
int qz_audio_clip(qz_audio *a,const char *path,unsigned offset,unsigned now);
void qz_audio_clip_stop(qz_audio *a);
void qz_audio_volume(qz_audio *a,const char *arg);
/* Generate bounded stereo PCM frames; returns 0 at the cue/loop boundary.
 * QZ_CUE_THEME is a quiet original loop; the player repeats it until stopped. */
unsigned qz_cue_pcm(qz_cue cue,unsigned offset,short *pcm,unsigned frames);
#endif
