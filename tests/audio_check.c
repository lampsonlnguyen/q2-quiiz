/* Host check of the held audio stream: a fake firmware answer, a fake q2video
 * that consumes PCM at real-time pace, and a fake ffmpeg that outputs a
 * constant tone. Built with QZ_AUDIO_* paths under AUDIO_DIR. */
#include "q2quiz/audio.h"
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <signal.h>
#include <unistd.h>
#include <time.h>
#include <sys/stat.h>
static unsigned now_ms(void){struct timespec t;clock_gettime(CLOCK_MONOTONIC,&t);return (unsigned)(t.tv_sec*1000u+t.tv_nsec/1000000u);}
static void put(const char *path,const char *s,int exec){FILE *f=fopen(path,"w");assert(f);fputs(s,f);fclose(f);if(exec)chmod(path,0755);}
static void get(const char *path,char *buf,size_t n){buf[0]=0;FILE *f=fopen(path,"r");if(!f)return;size_t k=fread(buf,1,n-1,f);buf[k]=0;fclose(f);}
static void run(qz_audio *a,unsigned ms){unsigned end=now_ms()+ms;while((int)(end-now_ms())>0){qz_audio_tick(a,now_ms());usleep(10000);}}
static void answer(qz_audio *a){
    char buf[64];get(QZ_AUDIO_REQUEST,buf,sizeof buf);assert(!strcmp(buf,"game\n"));
    put(QZ_AUDIO_REQUEST,"plughw:0,0\n",0);
    qz_audio_tick(a,now_ms());assert(a->state==2&&a->sink>0);
}
int main(void){
    signal(SIGPIPE,SIG_IGN);
    mkdir(AUDIO_DIR,0700);
    put(QZ_AUDIO_CAPS,"game audio audio2 dim\n",0);
    put(QZ_Q2VIDEO,"#!/usr/bin/env python3\nimport sys,time\n"
        "o=open('" AUDIO_DIR "/out.raw','ab',buffering=0)\n"
        "while True:\n b=sys.stdin.buffer.read(1764)\n if not b: break\n o.write(b); time.sleep(0.01)\n",1);
    /* 0.5 s of a constant 1000 sample, stereo s16le */
    put(QZ_FFMPEG,"#!/usr/bin/env python3\nimport sys\nsys.stdout.buffer.write(b'\\xe8\\x03'*44100)\n",1);
    put(AUDIO_DIR "/song.mp3","x",0);
    unlink(AUDIO_DIR "/out.raw");unlink(QZ_AUDIO_REQUEST);

    qz_audio a;qz_audio_init(&a);
    /* Clicks are dropped until the sound is held; an effect waits for it. */
    assert(qz_audio_cue(&a,QZ_CUE_CLICK,now_ms())==-1);
    assert(!qz_audio_hold(&a,now_ms())&&a.state==1);
    assert(!qz_audio_cue(&a,QZ_CUE_START,now_ms()));
    answer(&a);
    run(&a,700);
    assert(!qz_audio_cue(&a,QZ_CUE_CLICK,now_ms()));
    qz_audio_theme(&a,1);
    assert(!qz_audio_clip(&a,AUDIO_DIR "/song.mp3",30,now_ms()));
    unsigned start=now_ms();
    while(atomic_load(&a.clip_state)!=3&&now_ms()-start<4000)run(&a,20);
    assert(atomic_load(&a.clip_state)==3);
    assert(!qz_audio_cue(&a,QZ_CUE_RIGHT,now_ms()));
    run(&a,300);
    /* A clip outside the card is refused. */
    assert(qz_audio_clip(&a,"/etc/passwd",0,now_ms())==-1&&atomic_load(&a.clip_state)==-1);

    /* The output goes away: QUIIZ asks again and resumes the stream. */
    kill(a.sink,SIGKILL);
    run(&a,100);
    assert(a.state==1);
    answer(&a);
    run(&a,200);

    qz_audio_stop(&a);
    char buf[64];get(QZ_AUDIO_REQUEST,buf,sizeof buf);assert(!strcmp(buf,"music\n"));
    assert(a.state==0&&a.sink==0&&!a.thread_on);

    FILE *f=fopen(AUDIO_DIR "/out.raw","rb");assert(f);
    short s[2];long frames=0,loud=0,clip=0;int stereo=1;
    while(fread(s,sizeof s,1,f)==1){frames++;if(s[0]!=s[1])stereo=0;if(abs(s[0])>5000)loud++;if(s[0]>=1000-1600&&s[0]<=1000+2400&&s[0]!=0)clip++;}
    fclose(f);
    printf("audio: %ld frames streamed, %ld loud, %ld with clip/theme\n",frames,loud,clip);
    assert(stereo&&frames>44100&&loud>1000&&clip>10000);

    /* No answer from the firmware: give up after three seconds. */
    unlink(QZ_AUDIO_REQUEST);
    unsigned t=now_ms();assert(!qz_audio_hold(&a,t));qz_audio_tick(&a,t+3001);assert(a.state==-1);
    qz_audio_stop(&a);assert(a.state==0);
    /* Firmware without audio2 is never asked. */
    put(QZ_AUDIO_CAPS,"game audio dim\n",0);unlink(QZ_AUDIO_REQUEST);
    assert(qz_audio_hold(&a,now_ms())==-1&&a.state==-1&&access(QZ_AUDIO_REQUEST,F_OK));
    return 0;
}
