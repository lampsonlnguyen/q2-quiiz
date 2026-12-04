#ifndef Q2QUIZ_NET_H
#define Q2QUIZ_NET_H
#include <stddef.h>
/* Caller owns returned body. Cancellation is checked by curl's progress callback. */
int qz_mb_fetch(const char *artist,char **body,int (*cancel)(void *),void *ctx);
int qz_wd_fetch(const char *id,char **body,int (*cancel)(void *),void *ctx);
int qz_pack_download(int fd,int (*cancel)(void *),void (*progress)(void *,unsigned),void *ctx);
int qz_pack_checksum(char hex[65],int (*cancel)(void *),void *ctx);
#endif
