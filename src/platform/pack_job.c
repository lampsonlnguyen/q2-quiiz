#include "q2quiz/pack_job.h"
#include "q2quiz/net.h"
#include "q2quiz/pack.h"
#include "q2quiz/digest.h"
#include <string.h>
#include "q2quiz/sync_job.h"
#include <unistd.h>
#include <stdlib.h>
#include <stdio.h>
#define Q2_APP_ID "quiiz"
#include "q2_app_dir.h"   /* .quiiz, or .q2/apps/quiiz on Q2 Pod 2.x */
#define DEST q2_app_path("entertainment.db")
static int cancelled(void *ctx){qz_pack_job *j=ctx;return atomic_load(&j->cancel);}
static void progress(void *ctx,unsigned bytes){qz_pack_job *j=ctx;atomic_store(&j->bytes,bytes);}
static void *worker(void *ctx){
    qz_pack_job *j=ctx;char temp[512];snprintf(temp,sizeof temp,"%s.download.XXXXXX",DEST);
    char expected[65],actual[65];
    int held=0,result=qz_wifi_acquire(&j->cancel,&j->connecting,&held);
    if(result)goto finished;
    result=qz_pack_checksum(expected,cancelled,j);
    if(!result&&!qz_digest_file(DEST,actual,cancelled,j)&&!strcmp(expected,actual)&&!qz_pack_validate_cancel(DEST,NULL,cancelled,j)){result=2;goto finished;}
    if(result||cancelled(j))goto finished;
    result=-1;int fd=mkstemp(temp);
    if(fd>=0){
        result=qz_pack_download(fd,cancelled,progress,j);
        if(!result&&fsync(fd))result=-1;
        if(close(fd)&&!result)result=-1;
        if(!result&&!cancelled(j)){
            atomic_store(&j->validating,1);
            if(qz_digest_file(temp,actual,cancelled,j)||strcmp(expected,actual))result=-3;
            else if(qz_pack_validate_cancel(temp,NULL,cancelled,j))result=-1;
            else if(!cancelled(j)){if(rename(temp,DEST))result=-1;else result=0;}
            else result=1;
        }else if(cancelled(j))result=1;
        unlink(temp);
    }
finished:
    qz_wifi_release(held);
    if(result&&cancelled(j))result=1;
    atomic_store(&j->result,result);atomic_store(&j->done,1);return NULL;
}
void qz_pack_job_init(qz_pack_job *j){
    atomic_init(&j->connecting,0);atomic_init(&j->cancel,0);atomic_init(&j->done,0);atomic_init(&j->result,0);
    atomic_init(&j->validating,0);atomic_init(&j->bytes,0);j->running=0;
}
int qz_pack_job_start(qz_pack_job *j){
    if(j->running)return -1;
    atomic_store(&j->connecting,0);atomic_store(&j->cancel,0);atomic_store(&j->done,0);atomic_store(&j->result,0);
    atomic_store(&j->validating,0);atomic_store(&j->bytes,0);
    if(pthread_create(&j->thread,NULL,worker,j))return -1;
    j->running=1;return 0;
}
void qz_pack_job_cancel(qz_pack_job *j){if(j->running)atomic_store(&j->cancel,1);}
int qz_pack_job_poll(qz_pack_job *j){
    if(!j->running||!atomic_load(&j->done))return 0;
    pthread_join(j->thread,NULL);j->running=0;return 1;
}
void qz_pack_job_stop(qz_pack_job *j){if(j->running){qz_pack_job_cancel(j);pthread_join(j->thread,NULL);j->running=0;}}
