#ifndef Q2QUIIZ_SYNC_JOB_H
#define Q2QUIIZ_SYNC_JOB_H
#include <pthread.h>
#include <stdatomic.h>
typedef struct {
    pthread_t thread;
    atomic_int cancel,done,result;
    atomic_uint completed;
    int running;
} qz_sync_job;
int qz_wifi_connected(void);
void qz_sync_job_init(qz_sync_job *j);
int qz_sync_job_start(qz_sync_job *j);
void qz_sync_job_cancel(qz_sync_job *j);
int qz_sync_job_poll(qz_sync_job *j);
void qz_sync_job_stop(qz_sync_job *j);
#endif
