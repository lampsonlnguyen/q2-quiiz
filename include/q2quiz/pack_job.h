#ifndef Q2QUIZ_PACK_JOB_H
#define Q2QUIZ_PACK_JOB_H
#include <pthread.h>
#include <stdatomic.h>
typedef struct {
    pthread_t thread;
    atomic_int cancel,done,result,validating,connecting;
    atomic_uint bytes;
    int running;
} qz_pack_job;
void qz_pack_job_init(qz_pack_job *j);
int qz_pack_job_start(qz_pack_job *j);
void qz_pack_job_cancel(qz_pack_job *j);
int qz_pack_job_poll(qz_pack_job *j);
void qz_pack_job_stop(qz_pack_job *j);
#endif
