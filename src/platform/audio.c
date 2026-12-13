/* Q2 Pod audio2 ownership, held for a whole round.
 *
 * The firmware answers /tmp/q2-quiiz.audio only every 500 ms, and each new
 * PCM (Bluetooth above all) swallows its first few hundred milliseconds, so a
 * short cue that took and gave back the sound on its own was usually never
 * heard. Instead QUIIZ takes the sound once, keeps one q2video sink open and a
 * mixer thread feeds it continuously: silence, effects, clicks, the theme and
 * song clips (ffmpeg's PCM read from a pipe) are mixed into one stream, so a
 * cue starts within a few milliseconds of being asked for. */
#include "q2quiz/audio.h"
#include <stdio.h>
#include <string.h>
#include <unistd.h>
#include <fcntl.h>
#include <signal.h>
#include <sys/wait.h>
#include <sys/prctl.h>
#include <sys/socket.h>
#include <sys/un.h>
#include <errno.h>
#include <stdlib.h>
#include <time.h>
#ifndef QZ_AUDIO_REQUEST
#define QZ_AUDIO_REQUEST "/tmp/q2-quiiz.audio"
#endif
#ifndef QZ_AUDIO_CAPS
#define QZ_AUDIO_CAPS "/tmp/q2-addon.caps"
#endif
#ifndef QZ_Q2VIDEO
#define QZ_Q2VIDEO "/usr/bin/q2video"
#endif
#ifndef QZ_FFMPEG
#define QZ_FFMPEG "/usr/bin/ffmpeg"
#endif
#ifndef QZ_SINK_SOCK
#define QZ_SINK_SOCK "/tmp/q2sink.sock"
#endif
#ifndef QZ_CLIP_ROOT
#define QZ_CLIP_ROOT "/mnt/mmc/"
#endif
#define TEMP QZ_AUDIO_REQUEST ".tmp"
#define BLOCK 256u /* frames per mix pass: 5.8 ms */
#define HOLD_TIMEOUT 3000u
#define CLIP_TIMEOUT 5000u
#define EFFECT_STALE 1500u

static int request(const char *s){
    int fd=open(TEMP,O_WRONLY|O_CREAT|O_TRUNC|O_CLOEXEC,0600);
    if(fd<0)return -1;
    size_t len=strlen(s);
    ssize_t n=write(fd,s,len);
    int err=close(fd);
    if(n!=(ssize_t)len||err||rename(TEMP,QZ_AUDIO_REQUEST)){unlink(TEMP);return -1;}
    return 0;
}
static void child_setup(void){
    pid_t p=getppid();
    signal(SIGTERM,SIG_DFL);signal(SIGINT,SIG_DFL);signal(SIGPIPE,SIG_DFL);
    prctl(PR_SET_PDEATHSIG,SIGKILL);
    if(getppid()!=p||p==1)_exit(126);
    int fd=open("/dev/null",O_RDWR);
    if(fd>=0){dup2(fd,2);if(fd>2)close(fd);}
}
static void terminate(pid_t *p){
    if(*p>0){
        /* Reap first: never signal a child already collected elsewhere. */
        pid_t r;
        do { r=waitpid(*p,NULL,WNOHANG); } while(r<0&&errno==EINTR);
        if(r!=0){*p=0;return;}
        kill(*p,SIGKILL);
        while(waitpid(*p,NULL,0)<0&&errno==EINTR){}
        *p=0;
    }
}
static int exited(pid_t *p){
    if(*p<=0)return 0;
    int status=0;pid_t r=waitpid(*p,&status,WNOHANG);
    if(r==0||(r<0&&errno==EINTR))return 0;
    *p=0;
    return r>0&&WIFEXITED(status)&&WEXITSTATUS(status)==0?1:-1;
}
static int caps_audio2(void){
    char buf[1024];FILE *f=fopen(QZ_AUDIO_CAPS,"r");
    if(!f)return 1; /* unknown: ask, and time out if never answered */
    size_t n=fread(buf,1,sizeof buf-1,f);fclose(f);buf[n]=0;
    for(char *t=strtok(buf," \t\r\n");t;t=strtok(NULL," \t\r\n"))if(!strcmp(t,"audio2"))return 1;
    return 0;
}

/* Original, asset-free tunes. PCM is 44.1 kHz stereo. Each note has a
 * short attack and release; rests and loop boundaries are silent. */
static int tone(unsigned local,unsigned hz,unsigned length,unsigned gain){
    if(!hz||local>=length)return 0;
    unsigned phase=(local*hz)%44100u;
    int triangle=phase<22050u?(int)phase-11025:33075-(int)phase;
    unsigned ramp=length<880?length/4:220;
    unsigned env=local<ramp?local:length-local-1<ramp?length-local-1:ramp;
    /* Scale in two stages to avoid 32-bit overflow on MIPS. */
    return (triangle*(int)gain/11025)*(int)env/(int)ramp;
}
unsigned qz_cue_pcm(qz_cue cue,unsigned offset,short *pcm,unsigned frames){
    static const unsigned notes[QZ_CUE_COUNT][8]={
        [QZ_CUE_RIGHT]={784,1047,1319},[QZ_CUE_WRONG]={311,233},
        [QZ_CUE_TICK]={1175},[QZ_CUE_STREAK]={523,659,784,1047},
        [QZ_CUE_FINISH]={523,659,784,0,784,1047},
        [QZ_CUE_START]={392,523,659,784,0,659,784,1047},
        [QZ_CUE_TIMEOUT]={220,196,0,165},
        [QZ_CUE_HANDOFF]={440,0,660},
        [QZ_CUE_GAMEOVER]={392,330,262,196},
        [QZ_CUE_PERFECT]={523,659,784,1047,0,784,1047,1319},
        [QZ_CUE_CLICK]={2093},[QZ_CUE_KEY]={1568}
    };
    static const unsigned counts[QZ_CUE_COUNT]={0,3,2,1,4,6,8,4,3,4,8,1,1,0};
    /* Four bars of an original light arpeggio at 120 BPM, with bass
     * notes and short plucked melody (eight-second loop). */
    static const unsigned melody[32]={
        523,659,784,659,587,698,880,698,
        659,784,988,784,587,698,784,0,
        523,784,659,523,440,523,659,523,
        349,440,523,698,392,587,494,0
    };
    static const unsigned bass[8]={131,147,165,147,131,110,87,98};
    if(cue<=QZ_CUE_NONE||cue>=QZ_CUE_COUNT||!pcm)return 0;
    unsigned unit=cue==QZ_CUE_THEME?11025:cue==QZ_CUE_TICK?2646:cue==QZ_CUE_CLICK?441:cue==QZ_CUE_KEY?882:cue==QZ_CUE_FINISH?5292:cue==QZ_CUE_WRONG?6615:3528;
    unsigned gain=cue==QZ_CUE_CLICK||cue==QZ_CUE_KEY?3500:cue==QZ_CUE_TICK?6000:9000;
    unsigned total=unit*(cue==QZ_CUE_THEME?32:counts[cue]);
    if(offset>=total)return 0;
    if(frames>total-offset)frames=total-offset;
    for(unsigned i=0;i<frames;i++){
        unsigned pos=offset+i,local=pos%unit,step=pos/unit;
        int value;
        if(cue==QZ_CUE_THEME){
            value=tone(local,melody[step],unit*3/4,1500);
            value+=tone(pos%(unit*4),bass[step/4],unit*4-220,800);
        }else value=tone(local,notes[cue][step],unit,gain);
        pcm[i*2]=pcm[i*2+1]=(short)value;
    }
    return frames;
}

static void write_all(qz_audio *a,const char *p,size_t bytes){
    size_t done=0;
    while(done<bytes){
        ssize_t k=write(a->sink_fd,p+done,bytes-done);
        if(k<0&&errno==EINTR)continue;
        if(k<=0){atomic_store(&a->sink_dead,1);return;}
        done+=(size_t)k;
    }
}
static void *mixer(void *arg){
    qz_audio *a=arg;
    int mix[BLOCK*2];short out[BLOCK*2],part[BLOCK*2];
    unsigned char clip[BLOCK*4];size_t have=0;int clip_fd=-1;
    qz_cue effect=QZ_CUE_NONE,click=QZ_CUE_NONE;unsigned effect_pos=0,click_pos=0,theme_pos=0;
    unsigned effect_seq=0,click_seq=0;int theme=0;
    pthread_mutex_lock(&a->lock);effect_seq=a->effect_seq;click_seq=a->click_seq;
    /* A cue asked for while the sound was being taken plays first. */
    if(a->effect){effect=(qz_cue)a->effect;effect_seq--;}
    pthread_mutex_unlock(&a->lock);
    while(atomic_load(&a->run)&&!atomic_load(&a->sink_dead)){
        pthread_mutex_lock(&a->lock);
        if(a->effect_seq!=effect_seq){effect_seq=a->effect_seq;effect=(qz_cue)a->effect;effect_pos=0;}
        if(a->click_seq!=click_seq){click_seq=a->click_seq;click=(qz_cue)a->click;click_pos=0;}
        if(a->theme&&!theme)theme_pos=0;
        theme=a->theme;
        if(a->clip_fd!=clip_fd){clip_fd=a->clip_fd;have=0;}
        pthread_mutex_unlock(&a->lock);
        memset(mix,0,sizeof mix);
        if(clip_fd>=0){
            ssize_t r=read(clip_fd,clip+have,sizeof clip-have);
            if(r>0)have+=(size_t)r;
            unsigned frames=(unsigned)(have/4);
            if(frames){
                const short *s=(const short *)clip;
                for(unsigned i=0;i<frames*2;i++)mix[i]+=s[i];
                memmove(clip,clip+frames*4,have-frames*4);have-=frames*4;
                int starting=1;atomic_compare_exchange_strong(&a->clip_state,&starting,2);
            }
            if(r==0){
                pthread_mutex_lock(&a->lock);
                if(a->clip_fd==clip_fd){close(clip_fd);a->clip_fd=-1;
                    int st=atomic_load(&a->clip_state);atomic_store(&a->clip_state,st==2?3:-1);}
                pthread_mutex_unlock(&a->lock);
                clip_fd=-1;have=0;
            }
        }
        if(theme){
            unsigned n=qz_cue_pcm(QZ_CUE_THEME,theme_pos,part,BLOCK);
            if(n<BLOCK){theme_pos=0;n+=qz_cue_pcm(QZ_CUE_THEME,0,part+n*2,BLOCK-n);}
            for(unsigned i=0;i<n*2;i++)mix[i]+=part[i];
            theme_pos+=BLOCK;theme_pos%=352800u;
        }
        if(effect!=QZ_CUE_NONE){
            unsigned n=qz_cue_pcm(effect,effect_pos,part,BLOCK);
            for(unsigned i=0;i<n*2;i++)mix[i]+=part[i];
            effect_pos+=n;if(n<BLOCK)effect=QZ_CUE_NONE;
        }
        if(click!=QZ_CUE_NONE){
            unsigned n=qz_cue_pcm(click,click_pos,part,BLOCK);
            for(unsigned i=0;i<n*2;i++)mix[i]+=part[i];
            click_pos+=n;if(n<BLOCK)click=QZ_CUE_NONE;
        }
        for(unsigned i=0;i<BLOCK*2;i++)out[i]=(short)(mix[i]>32767?32767:mix[i]<-32768?-32768:mix[i]);
        write_all(a,(const char *)out,sizeof out);
    }
    return NULL;
}

void qz_audio_init(qz_audio *a){
    memset(a,0,sizeof *a);
    a->sink_fd=a->clip_fd=-1;
    pthread_mutex_init(&a->lock,NULL);
}
static void stop_stream(qz_audio *a){
    atomic_store(&a->run,0);
    /* Give the firmware sink a bounded chance to exit cooperatively; its
     * end also unblocks the mixer's write. */
    if(a->sink>0){
        int fd=socket(AF_UNIX,SOCK_DGRAM|SOCK_CLOEXEC,0);
        if(fd>=0){
            struct sockaddr_un addr={.sun_family=AF_UNIX};strcpy(addr.sun_path,QZ_SINK_SOCK);
            unsigned char q='q';
            if(sendto(fd,&q,1,MSG_DONTWAIT,(struct sockaddr *)&addr,sizeof addr)==1){
                for(int i=0;i<10&&a->sink>0;i++){
                    struct timespec delay={.tv_sec=0,.tv_nsec=20000000};
                    nanosleep(&delay,NULL);exited(&a->sink);
                }
            }
            close(fd);
        }
    }
    terminate(&a->sink);
    if(a->thread_on){pthread_join(a->thread,NULL);a->thread_on=0;}
    if(a->sink_fd>=0){close(a->sink_fd);a->sink_fd=-1;}
    atomic_store(&a->sink_dead,0);
}
void qz_audio_clip_stop(qz_audio *a){
    terminate(&a->decoder);
    pthread_mutex_lock(&a->lock);
    if(a->clip_fd>=0){close(a->clip_fd);a->clip_fd=-1;}
    pthread_mutex_unlock(&a->lock);
    a->clip_pending=0;atomic_store(&a->clip_state,0);
}
void qz_audio_stop(qz_audio *a){
    qz_audio_clip_stop(a);
    stop_stream(a);
    pthread_mutex_lock(&a->lock);a->effect=a->click=a->theme=0;pthread_mutex_unlock(&a->lock);
    if(a->state==1||a->state==2){
        /* Retry transient handoff failures before discarding ownership state. */
        int i;for(i=0;i<3&&request("music\n");i++){}
        if(i==3)perror("QUIIZ: audio handoff to music failed");
    }
    a->state=0;
}
int qz_audio_hold(qz_audio *a,unsigned now){
    if(a->state==1||a->state==2)return 0;
    if(access(QZ_Q2VIDEO,X_OK)||!caps_audio2()){a->state=-1;return -1;}
    if(request("game\n")){a->state=-1;return -1;}
    a->requested_at=now;a->state=1;return 0;
}
static int launch_sink(qz_audio *a){
    int fd[2];if(pipe2(fd,O_CLOEXEC))return -1;
#ifdef F_SETPIPE_SZ
    /* A small pipe keeps a cue's latency at the sink's own buffer. */
    fcntl(fd[1],F_SETPIPE_SZ,4096);
#endif
    a->sink=fork();
    if(!a->sink){
        child_setup();dup2(fd[0],0);close(fd[0]);close(fd[1]);
        execl(QZ_Q2VIDEO,"q2video","-s",a->device,a->volume,(char *)0);_exit(127);
    }
    close(fd[0]);
    if(a->sink<0){a->sink=0;close(fd[1]);return -1;}
    a->sink_fd=fd[1];
    atomic_store(&a->sink_dead,0);atomic_store(&a->run,1);
    if(pthread_create(&a->thread,NULL,mixer,a)){atomic_store(&a->run,0);terminate(&a->sink);close(a->sink_fd);a->sink_fd=-1;return -1;}
    a->thread_on=1;return 0;
}
static int launch_clip(qz_audio *a,unsigned now){
    int fd[2];if(pipe2(fd,O_CLOEXEC))return -1;
    a->decoder=fork();
    if(!a->decoder){
        child_setup();dup2(fd[1],1);close(fd[0]);close(fd[1]);
        char offset[16];snprintf(offset,sizeof offset,"%u",a->offset);
        execl(QZ_FFMPEG,"ffmpeg","-nostdin","-v","error","-ss",offset,"-i",a->path,
              "-t","10","-map","0:a:0","-vn","-ac","2","-ar","44100","-f","s16le","pipe:1",(char *)0);
        _exit(127);
    }
    close(fd[1]);
    if(a->decoder<0){a->decoder=0;close(fd[0]);return -1;}
    fcntl(fd[0],F_SETFL,fcntl(fd[0],F_GETFL)|O_NONBLOCK);
    pthread_mutex_lock(&a->lock);a->clip_fd=fd[0];pthread_mutex_unlock(&a->lock);
    a->clip_at=now;return 0;
}
int qz_audio_clip(qz_audio *a,const char *path,unsigned offset,unsigned now){
    qz_audio_clip_stop(a);
    if(!path||strncmp(path,QZ_CLIP_ROOT,strlen(QZ_CLIP_ROOT))||strlen(path)>=sizeof a->path||
       access(path,R_OK)||access(QZ_FFMPEG,X_OK)){atomic_store(&a->clip_state,-1);return -1;}
    strcpy(a->path,path);a->offset=offset;
    atomic_store(&a->clip_state,1);
    if(a->state!=2){
        a->clip_pending=1;a->clip_at=now;
        if(a->state!=1&&qz_audio_hold(a,now)){atomic_store(&a->clip_state,-1);a->clip_pending=0;return -1;}
        return 0;
    }
    if(launch_clip(a,now)){atomic_store(&a->clip_state,-1);return -1;}
    return 0;
}
int qz_audio_cue(qz_audio *a,qz_cue cue,unsigned now){
    if(cue<=QZ_CUE_NONE||cue>=QZ_CUE_THEME)return -1;
    int click=cue==QZ_CUE_CLICK||cue==QZ_CUE_KEY;
    if(a->state!=2&&(click||a->state!=1))return -1; /* clicks never wait for the sound */
    pthread_mutex_lock(&a->lock);
    if(click){a->click=(int)cue;a->click_seq++;}
    else{a->effect=(int)cue;a->effect_seq++;a->effect_at=now;}
    pthread_mutex_unlock(&a->lock);
    return 0;
}
void qz_audio_theme(qz_audio *a,int on){
    pthread_mutex_lock(&a->lock);a->theme=!!on;pthread_mutex_unlock(&a->lock);
}
void qz_audio_tick(qz_audio *a,unsigned now){
    if(a->state==1){
        char line[128]="",dev[64]="",vol[8]="h0",extra;
        FILE *f=fopen(QZ_AUDIO_REQUEST,"r");
        if(f){if(!fgets(line,sizeof line,f))line[0]=0;fclose(f);}
        int n=sscanf(line,"%63s %7s %c",dev,vol,&extra);
        if((n==1||n==2)&&(!strcmp(dev,"plughw:0,0")||!strcmp(dev,"plug:bluealsa")||!strcmp(dev,"usb"))){
            if(n==1&&strcmp(dev,"plughw:0,0"))goto fail;
            const char *v=vol[0]=='h'?vol+1:vol;char *end;
            long level=strtol(v,&end,10);
            if(!*v||*end||level<0||level>100)goto fail;
            strcpy(a->device,dev);strcpy(a->volume,vol);
            /* A jingle asked for long ago is no longer news. */
            pthread_mutex_lock(&a->lock);if(a->effect&&now-a->effect_at>EFFECT_STALE)a->effect=0;pthread_mutex_unlock(&a->lock);
            if(launch_sink(a))goto fail;
            a->state=2;a->started_at=now;
            if(a->clip_pending){a->clip_pending=0;if(launch_clip(a,now))atomic_store(&a->clip_state,-1);}
        }else if(now-a->requested_at>=HOLD_TIMEOUT)goto fail;
    }else if(a->state==2){
        int s=exited(&a->sink);
        if(s||atomic_load(&a->sink_dead)){
            /* The output went away (a headset unplugged, Bluetooth dropped):
             * ask again for the current output; the firmware still lets us
             * hold the sound, so it answers with the new arguments. */
            qz_audio_clip_stop(a);stop_stream(a);
            if(now-a->retry_at<3000u)goto fail;
            a->retry_at=now;
            if(request("game\n"))goto fail;
            a->requested_at=now;a->state=1;return;
        }
    }
    if(a->decoder>0){
        int d=exited(&a->decoder);
        if(d<0&&atomic_load(&a->clip_state)==1){qz_audio_clip_stop(a);atomic_store(&a->clip_state,-1);}
    }
    if(atomic_load(&a->clip_state)==1&&now-a->clip_at>=CLIP_TIMEOUT){qz_audio_clip_stop(a);atomic_store(&a->clip_state,-1);}
    return;
fail:
    if(atomic_load(&a->clip_state)>0||a->clip_pending){qz_audio_clip_stop(a);atomic_store(&a->clip_state,-1);}
    qz_audio_stop(a);a->state=-1;
}
void qz_audio_volume(qz_audio *a,const char *arg){
    if(a->state!=2||!arg||a->volume[0]=='h')return;
    char *end;long level=strtol(arg,&end,10);
    if(!*arg||*end||level<0||level>100)return;
    int fd=socket(AF_UNIX,SOCK_DGRAM|SOCK_CLOEXEC,0);
    if(fd<0)return;
    struct sockaddr_un addr={.sun_family=AF_UNIX};strcpy(addr.sun_path,QZ_SINK_SOCK);
    unsigned char msg[2]={'v',(unsigned char)level};
    sendto(fd,msg,sizeof msg,MSG_DONTWAIT,(struct sockaddr *)&addr,sizeof addr);close(fd);
}
