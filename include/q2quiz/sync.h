#ifndef Q2QUIZ_SYNC_H
#define Q2QUIZ_SYNC_H
typedef struct {char id[37],area[512];} qz_mb_fact;
/* 1 unique match with fact, 0 no usable match, -1 invalid response. */
int qz_mb_parse(const char *json,const char *artist,qz_mb_fact *out);
/* Explicit caller consent required; at most 25 names per batch. */
int qz_sync(const char *library,const char *cache,int (*cancel)(void *),void (*progress)(void *,unsigned,unsigned),void *ctx);
#endif
