/* Q2 Pod audio2 ownership; firmware q2video PCM sink and stock ffmpeg. */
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
#define REQUEST "/tmp/q2-quiiz.audio"
#define TEMP "/tmp/q2-quiiz.audio.tmp"
#define SINK "/tmp/q2sink.sock"
static int request(const char *s){
    int fd=open(TEMP,O_WRONLY|O_CREAT|O_TRUNC|O_CLOEXEC,0600);
    if(fd<0)return -1;
    size_t len=strlen(s);
    ssize_t n=write(fd,s,len);
    int err=close(fd);
    if(n!=(ssize_t)len||err||rename(TEMP,REQUEST)){unlink(TEMP);return -1;}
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
static void release(qz_audio *a){
    terminate(&a->decoder);
    /* Give the firmware sink a bounded chance to exit cooperatively. */
    if(a->sink>0){
        int fd=socket(AF_UNIX,SOCK_DGRAM|SOCK_CLOEXEC,0);
        if(fd>=0){
            struct sockaddr_un addr={.sun_family=AF_UNIX};strcpy(addr.sun_path,SINK);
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
    if(a->state==1||a->state==2){
        /* Retry transient handoff failures before discarding ownership state. */
        for(int i=0;i<3;i++)if(!request("music\n"))return;
        perror("QUIIZ: audio handoff to music failed");
    }
}
void qz_audio_stop(qz_audio *a){release(a);a->state=0;}
int qz_audio_begin(qz_audio *a,const char *path,unsigned offset,unsigned now){
    qz_audio_stop(a);
    if(!path||strncmp(path,"/mnt/mmc/",9)||strlen(path)>=sizeof a->path||
       access(path,R_OK)||access("/usr/bin/ffmpeg",X_OK)||access("/usr/bin/q2video",X_OK)){
        a->state=-1;return -1;
    }
    a->cue=QZ_CUE_NONE;strcpy(a->path,path);a->offset=offset;
    if(request("game\n")){a->state=-1;return -1;}
    a->requested_at=now;a->state=1;return 0;
}
/* Original, asset-free tunes. PCM is 44.1 kHz stereo. Each note has a
 * short attack and release; rests and loop boundaries are silent. */
static int tone(unsigned local,unsigned hz,unsigned length,unsigned gain){
    if(!hz||local>=length)return 0;
    unsigned phase=(local*hz)%44100u;
    int triangle=phase<22050u?(int)phase-11025:33075-(int)phase;
    unsigned env=local<220?local:length-local-1<220?length-local-1:220;
    /* Scale in two stages to avoid 32-bit overflow on MIPS. */
    return (triangle*(int)gain/11025)*(int)env/220;
}
unsigned qz_cue_pcm(qz_cue cue,unsigned offset,short *pcm,unsigned frames){
    static const unsigned notes[QZ_CUE_COUNT][8]={
        [QZ_CUE_RIGHT]={660,880},[QZ_CUE_WRONG]={330,220},
        [QZ_CUE_TICK]={880},[QZ_CUE_STREAK]={523,659,784,1047},
        [QZ_CUE_FINISH]={523,659,784,0,784,1047},
        [QZ_CUE_START]={392,523,659,784,0,659,784,1047},
        [QZ_CUE_TIMEOUT]={220,196,0,165},
        [QZ_CUE_HANDOFF]={440,0,660},
        [QZ_CUE_GAMEOVER]={392,330,262,196},
        [QZ_CUE_PERFECT]={523,659,784,1047,0,784,1047,1319}
    };
    static const unsigned counts[QZ_CUE_COUNT]={0,2,2,1,4,6,8,4,3,4,8,0};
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
    unsigned unit=cue==QZ_CUE_THEME?11025:cue==QZ_CUE_TICK?2646:cue==QZ_CUE_FINISH?5292:3528;
    unsigned total=unit*(cue==QZ_CUE_THEME?32:counts[cue]);
    if(offset>=total)return 0;
    if(frames>total-offset)frames=total-offset;
    for(unsigned i=0;i<frames;i++){
        unsigned pos=offset+i,local=pos%unit,step=pos/unit;
        int value;
        if(cue==QZ_CUE_THEME){
            value=tone(local,melody[step],unit*3/4,650);
            value+=tone(pos%(unit*4),bass[step/4],unit*4-220,350);
        }else value=tone(local,notes[cue][step],unit,3000);
        pcm[i*2]=pcm[i*2+1]=(short)value;
    }
    return frames;
}
int qz_audio_cue(qz_audio *a,qz_cue cue,unsigned now){
    if(cue<=QZ_CUE_NONE||cue>=QZ_CUE_COUNT||a->state==1||a->state==2)return -1;
    if(access("/usr/bin/q2video",X_OK))return -1;
    a->cue=cue;
    if(request("game\n")){a->state=-1;return -1;}
    a->requested_at=now;a->state=1;return 0;
}
static void play_cue(qz_cue cue){
    short pcm[512];unsigned offset=0,n;
    for(;;){
        n=qz_cue_pcm(cue,offset,pcm,256);
        if(!n){if(cue==QZ_CUE_THEME){offset=0;continue;}break;}
        size_t bytes=n*2*sizeof(short),done=0;
        while(done<bytes){
            ssize_t k=write(1,(const char*)pcm+done,bytes-done);
            if(k<0&&errno==EINTR)continue;
            if(k<=0)_exit(1);
            done+=(size_t)k;
        }
        offset+=n;
    }
    _exit(0);
}
static int launch(qz_audio *a){
    int fd[2];if(pipe2(fd,O_CLOEXEC))return -1;
    a->sink=fork();
    if(!a->sink){
        child_setup();dup2(fd[0],0);close(fd[0]);close(fd[1]);
        execl("/usr/bin/q2video","q2video","-s",a->device,a->volume,(char *)0);_exit(127);
    }
    if(a->sink<0){close(fd[0]);close(fd[1]);return -1;}
    a->decoder=fork();
    if(!a->decoder){
        child_setup();dup2(fd[1],1);close(fd[0]);close(fd[1]);
        if(a->cue!=QZ_CUE_NONE)play_cue(a->cue);
        char offset[16];snprintf(offset,sizeof offset,"%u",a->offset);
        execl("/usr/bin/ffmpeg","ffmpeg","-nostdin","-v","error","-ss",offset,"-i",a->path,
              "-t","10","-map","0:a:0","-vn","-ac","2","-ar","44100","-f","s16le","pipe:1",(char *)0);
        _exit(127);
    }
    close(fd[0]);close(fd[1]);return a->decoder<0?-1:0;
}
void qz_audio_tick(qz_audio *a,unsigned now){
    if(a->state==1){
        char line[128]="",dev[64]="",vol[8]="h0",extra;
        FILE *f=fopen(REQUEST,"r");
        if(f){if(!fgets(line,sizeof line,f))line[0]=0;fclose(f);}
        int n=sscanf(line,"%63s %7s %c",dev,vol,&extra);
        if((n==1||n==2)&&(!strcmp(dev,"plughw:0,0")||!strcmp(dev,"plug:bluealsa")||!strcmp(dev,"usb"))){
            if(n==1&&strcmp(dev,"plughw:0,0"))goto fail;
            const char *v=vol[0]=='h'?vol+1:vol;char *end;
            long level=strtol(v,&end,10);
            if(!*v||*end||level<0||level>100)goto fail;
            strcpy(a->device,dev);strcpy(a->volume,vol);
            if(launch(a))goto fail;
            a->state=2;a->started_at=now;
        }else if(now-a->requested_at>=(a->cue==QZ_CUE_TICK?700u:3000u))goto fail;
    }else if(a->state==2){
        int d=exited(&a->decoder),s=exited(&a->sink);
        if(d<0||s<0||(a->cue==QZ_CUE_THEME?(d||s):now-a->started_at>=18000))goto fail;
        if(!a->sink&&!a->decoder){release(a);a->state=3;}
    }
    return;
fail:
    release(a);a->state=-1;
}
void qz_audio_volume(qz_audio *a,const char *arg){
    if(a->state!=2||!arg||a->volume[0]=='h')return;
    char *end;long level=strtol(arg,&end,10);
    if(!*arg||*end||level<0||level>100)return;
    int fd=socket(AF_UNIX,SOCK_DGRAM|SOCK_CLOEXEC,0);
    if(fd<0)return;
    struct sockaddr_un addr={.sun_family=AF_UNIX};strcpy(addr.sun_path,SINK);
    unsigned char msg[2]={'v',(unsigned char)level};
    sendto(fd,msg,sizeof msg,MSG_DONTWAIT,(struct sockaddr *)&addr,sizeof addr);close(fd);
}
