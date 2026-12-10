/* Offline-safe worker dispatch: no wireless association preflight in normal builds. */
#include "q2quiz/sync_job.h"
#include "q2quiz/pack_job.h"
#include "q2quiz/sync.h"
#include "q2quiz/net.h"
#include "q2quiz/pack.h"
#include "q2quiz/digest.h"
#include <assert.h>
#include <time.h>
static unsigned mb_calls,wd_calls,checksum_calls;
int qz_sync(const char *library,const char *cache,int (*cancel)(void *),void (*progress)(void *,unsigned,unsigned),void *ctx){
    (void)library;(void)cache;
    mb_calls++;
    if(cancel(ctx))return 1;
    progress(ctx,1,25);return 0;
}
int qz_wd_sync(const char *cache,int (*cancel)(void *),void (*progress)(void *,unsigned,unsigned),void *ctx){
    (void)cache;
    wd_calls++;
    if(cancel(ctx))return 1;
    progress(ctx,1,25);return 0;
}
int qz_pack_checksum(char hex[65],int (*cancel)(void *),void *ctx){
    (void)hex;(void)cancel;(void)ctx;checksum_calls++;return -1;
}
int qz_pack_download(int fd,int (*cancel)(void *),void (*progress)(void *,unsigned),void *ctx){
    (void)fd;(void)cancel;(void)progress;(void)ctx;assert(!"download must not begin without checksum");return -1;
}
int qz_pack_validate_cancel(const char *path,qz_pack_info *info,int (*cancel)(void *),void *ctx){
    (void)path;(void)info;(void)cancel;(void)ctx;assert(!"failed checksum must not touch the pack");return -1;
}
int qz_digest_file(const char *path,char hex[65],int (*cancel)(void *),void *ctx){
    (void)path;(void)hex;(void)cancel;(void)ctx;assert(!"failed checksum must not touch the pack");return -1;
}
static void wait_done(atomic_int *done){
    struct timespec delay={0,10000000};
    for(unsigned i=0;i<300&&!atomic_load(done);i++)nanosleep(&delay,0);
    assert(atomic_load(done));
}
int main(void){
    atomic_int cancel=0,connecting=1;int held=99;
    assert(qz_wifi_acquire(&cancel,&connecting,&held)==0);
    assert(!held&&!atomic_load(&connecting));
    atomic_store(&cancel,1);
    assert(qz_wifi_acquire(&cancel,&connecting,&held)==1&&!held);
    qz_sync_job sync;qz_sync_job_init(&sync);
    assert(qz_sync_job_start(&sync)==0);
    wait_done(&sync.done);
    assert(qz_sync_job_poll(&sync)==1&&atomic_load(&sync.result)==0);
    assert(mb_calls==1&&wd_calls==1&&!sync.running);
    qz_pack_job pack;qz_pack_job_init(&pack);
    assert(qz_pack_job_start(&pack)==0);
    wait_done(&pack.done);
    assert(qz_pack_job_poll(&pack)==1&&atomic_load(&pack.result)==-1);
    assert(checksum_calls==1&&!pack.running&&!atomic_load(&pack.connecting));
    return 0;
}
