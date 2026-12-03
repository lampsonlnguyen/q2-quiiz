#include "q2quiz/sync_job.h"
#include "q2quiz/sync.h"
#include <stdio.h>
#include <string.h>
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
static int cancelled(void *ctx){qz_sync_job *j=ctx;return atomic_load(&j->cancel);}
static void progress(void *ctx,unsigned n,unsigned total){qz_sync_job *j=ctx;(void)total;atomic_store(&j->completed,n);}
static void wd_progress(void *ctx,unsigned n,unsigned total){progress(ctx,25+n,25+total);}
static void *worker(void *ctx){
    qz_sync_job *j=ctx;
    int result=qz_sync("/mnt/data/database.db","/mnt/mmc/.quiiz/musicbrainz.db",cancelled,progress,j);
    if(!result&&!cancelled(j)){atomic_store(&j->completed,25);result=qz_wd_sync("/mnt/mmc/.quiiz/musicbrainz.db",cancelled,wd_progress,j);}
    atomic_store(&j->result,result);atomic_store(&j->done,1);return 0;
}
void qz_sync_job_init(qz_sync_job *j){
    atomic_init(&j->cancel,0);atomic_init(&j->done,0);atomic_init(&j->result,0);atomic_init(&j->completed,0);j->running=0;
}
int qz_sync_job_start(qz_sync_job *j){
    if(j->running)return -1;
    if(!qz_wifi_connected())return -2;
    atomic_store(&j->cancel,0);atomic_store(&j->done,0);atomic_store(&j->result,0);atomic_store(&j->completed,0);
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
