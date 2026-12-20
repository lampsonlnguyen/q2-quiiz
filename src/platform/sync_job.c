#define _POSIX_C_SOURCE 200809L
#include "q2quiz/sync_job.h"
#include "q2quiz/sync.h"
#include <stdio.h>
#include <string.h>
#include <unistd.h>
#include <stdlib.h>
#include <time.h>
#include <errno.h>
#define Q2_APP_ID "quiiz"
#include "q2_app_dir.h"   /* .quiiz, or .q2/apps/quiiz on Q2 Pod 2.x */
#define WIFI_HOLD "/tmp/q2-quiiz.wifi"
/* Read kernel wireless association information, without network probes. */
int qz_wifi_connected(void){
    FILE *f=fopen("/proc/net/wireless","r");if(!f)return 0;
    char line[256];int connected=0;
    while(fgets(line,sizeof line,f)){
        char *colon=strchr(line,':');if(!colon)continue;
        unsigned status;double quality,level,noise;
        if(sscanf(colon+1,"%x %lf %lf %lf",&status,&quality,&level,&noise)==4&&quality>0){connected=1;break;}
    }
    fclose(f);return connected;
}
#ifdef QZ_EXPERIMENTAL_GAMEWIFI
/* The firmware owns the radio and respects the user's Wi-Fi switch. */
static int gamewifi_cap(void){
    FILE *f=fopen("/tmp/q2-addon.caps","r");if(!f)return 0;
    char word[64];int found=0;
    while(fscanf(f,"%63s",word)==1)if(!strcmp(word,"gamewifi")){found=1;break;}
    fclose(f);return found;
}
void qz_wifi_release(int held){if(held)unlink(WIFI_HOLD);}
int qz_wifi_acquire(atomic_int *cancel,atomic_int *connecting,int *held){
    *held=0;
    if(atomic_load(cancel))return 1;
    if(!gamewifi_cap())return 0; /* Older firmware: try HTTPS directly. */
    char temp[]=WIFI_HOLD ".XXXXXX";
    int fd=mkstemp(temp);if(fd<0)return -2;
    char pid[32];int len=snprintf(pid,sizeof pid,"%ld\n",(long)getpid());
    int ok=write(fd,pid,(size_t)len)==len;
    if(close(fd))ok=0;
    if(!ok||rename(temp,WIFI_HOLD)){unlink(temp);return -2;}
    *held=1;
    atomic_store(connecting,1);
    int result=-2;
    for(unsigned i=0;i<80;i++){
        if(atomic_load(cancel)){result=1;break;}
        if(qz_wifi_connected()){result=0;break;}
        struct timespec delay={0,250000000};
        while(nanosleep(&delay,&delay)&&errno==EINTR){if(atomic_load(cancel))break;}
    }
    atomic_store(connecting,0);
    if(result){qz_wifi_release(*held);*held=0;}
    return result;
}
#else
/* Wordle-style default: libcurl determines reachability, not /proc/net/wireless.
 * Keep the experimental firmware interface disabled until tested on-device. */
void qz_wifi_release(int held){(void)held;}
int qz_wifi_acquire(atomic_int *cancel,atomic_int *connecting,int *held){
    *held=0;
    atomic_store(connecting,0);
    return atomic_load(cancel)?1:0;
}
#endif
static int cancelled(void *ctx){qz_sync_job *j=ctx;return atomic_load(&j->cancel);}
static void progress(void *ctx,unsigned n,unsigned total){qz_sync_job *j=ctx;(void)total;atomic_store(&j->completed,n);}
static void wd_progress(void *ctx,unsigned n,unsigned total){progress(ctx,25+n,25+total);}
static void *worker(void *ctx){
    qz_sync_job *j=ctx;
    int held=0,result=qz_wifi_acquire(&j->cancel,&j->connecting,&held);
    if(!result)result=qz_sync("/mnt/data/database.db",q2_app_path("musicbrainz.db"),cancelled,progress,j);
    if(!result&&!cancelled(j)){atomic_store(&j->completed,25);result=qz_wd_sync(q2_app_path("musicbrainz.db"),cancelled,wd_progress,j);}
    qz_wifi_release(held);
    atomic_store(&j->result,result);atomic_store(&j->done,1);return 0;
}
void qz_sync_job_init(qz_sync_job *j){
    atomic_init(&j->connecting,0);atomic_init(&j->cancel,0);atomic_init(&j->done,0);atomic_init(&j->result,0);atomic_init(&j->completed,0);j->running=0;
}
int qz_sync_job_start(qz_sync_job *j){
    if(j->running)return -1;
    atomic_store(&j->connecting,0);atomic_store(&j->cancel,0);atomic_store(&j->done,0);atomic_store(&j->result,0);atomic_store(&j->completed,0);
    if(pthread_create(&j->thread,0,worker,j))return -1;
    j->running=1;return 0;
}
void qz_sync_job_cancel(qz_sync_job *j){if(j->running)atomic_store(&j->cancel,1);}
int qz_sync_job_poll(qz_sync_job *j){
    if(!j->running||!atomic_load(&j->done))return 0;
    pthread_join(j->thread,0);j->running=0;return 1;
}
void qz_sync_job_stop(qz_sync_job *j){
    if(j->running){qz_sync_job_cancel(j);pthread_join(j->thread,0);j->running=0;}
}
