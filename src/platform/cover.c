/* Decode a bounded cover image asynchronously using stock FFmpeg. */
#include "q2quiz/cover.h"
#include <unistd.h>
#include <fcntl.h>
#include <signal.h>
#include <sys/wait.h>
#include <sys/prctl.h>
#include <errno.h>
#include <string.h>
#include <strings.h>
void qz_cover_stop(qz_cover *c){
    if(c->state==1&&c->fd>=0)close(c->fd);
    if(c->pid>0){kill(c->pid,SIGKILL);while(waitpid(c->pid,0,0)<0&&errno==EINTR){}}
    c->pid=0;c->fd=-1;c->state=0;c->used=0;
}
int qz_cover_begin(qz_cover *c,const char *path,int embedded,unsigned now){
    qz_cover_stop(c);
    int p[2];
    if(embedded){
        const char *ext=path?strrchr(path,'.'):NULL;
        if(!ext||(strcasecmp(ext,".mp3")&&strcasecmp(ext,".flac")&&strcasecmp(ext,".m4a")&&strcasecmp(ext,".aac")&&strcasecmp(ext,".ogg")&&strcasecmp(ext,".opus")&&strcasecmp(ext,".wav"))){c->state=-1;return -1;}
    }
    if(!path||strncmp(path,"/mnt/mmc/",9)||pipe2(p,O_CLOEXEC)){c->state=-1;return -1;}
    pid_t parent=getpid(),pid=fork();
    if(!pid){
        signal(SIGTERM,SIG_DFL);signal(SIGINT,SIG_DFL);
        prctl(PR_SET_PDEATHSIG,SIGKILL);if(getppid()!=parent)_exit(126);
        dup2(p[1],1);close(p[0]);close(p[1]);
        int n=open("/dev/null",O_RDWR);if(n>=0){dup2(n,2);if(n>2)close(n);}
        execl("/usr/bin/ffmpeg","ffmpeg","-nostdin","-v","error","-i",path,"-map","0:v:0","-an","-frames:v","1","-vf","scale=112:112:force_original_aspect_ratio=decrease,pad=112:112:(ow-iw)/2:(oh-ih)/2","-pix_fmt","rgb24","-f","rawvideo","pipe:1",(char*)0);_exit(127);
    }
    close(p[1]);if(pid<0){close(p[0]);c->state=-1;return -1;}
    c->pid=pid;c->fd=p[0];c->state=1;c->start=now;
    if(fcntl(c->fd,F_SETFL,O_NONBLOCK)<0){qz_cover_stop(c);c->state=-1;return -1;}
    return 0;
}
void qz_cover_tick(qz_cover *c,unsigned now){
    if(c->state!=1)return;
    while(c->used<sizeof c->rgb){
        ssize_t n=read(c->fd,c->rgb+c->used,sizeof c->rgb-c->used);
        if(n>0)c->used+=(unsigned)n;
        else if(n<0&&errno==EINTR)continue;
        else if(n<0&&(errno==EAGAIN||errno==EWOULDBLOCK))break;
        else goto fail;
    }
    if(c->used==sizeof c->rgb){qz_cover_stop(c);c->state=2;return;}
    if(now-c->start<5000)return;
fail:qz_cover_stop(c);c->state=-1;
}
