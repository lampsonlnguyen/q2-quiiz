#include "q2quiz/sync_job.h"
#include "q2quiz/sync.h"
static int cancelled(void *ctx){qz_sync_job *j=ctx;return atomic_load(&j->cancel);}
static void progress(void *ctx,unsigned n,unsigned total){qz_sync_job *j=ctx;(void)total;atomic_store(&j->completed,n);}
static void *worker(void *ctx){
    qz_sync_job *j=ctx;
    int result=qz_sync("/mnt/data/database.db","/mnt/mmc/.quiiz/musicbrainz.db",cancelled,progress,j);
    atomic_store(&j->result,result);atomic_store(&j->done,1);return 0;
}
void qz_sync_job_init(qz_sync_job *j){
    atomic_init(&j->cancel,0);atomic_init(&j->done,0);atomic_init(&j->result,0);atomic_init(&j->completed,0);j->running=0;
}
int qz_sync_job_start(qz_sync_job *j){
    if(j->running)return -1;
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
