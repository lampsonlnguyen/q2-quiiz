#ifndef Q2QUIZ_DIGEST_H
#define Q2QUIZ_DIGEST_H
int qz_digest_file(const char *path,char hex[65],int (*cancel)(void *),void *ctx);
int qz_digest_parse(const char *text,unsigned length,char hex[65]);
#endif
