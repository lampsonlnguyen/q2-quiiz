#ifndef Q2QUIZ_PACK_H
#define Q2QUIZ_PACK_H
typedef struct {unsigned movies,tv,bytes,other;} qz_pack_info;
int qz_pack_validate(const char *path,qz_pack_info *info);
int qz_pack_install(const char *source,const char *dest);
int qz_pack_remove(const char *path);
int qz_pack_validate_cancel(const char *path,qz_pack_info *info,int (*cancel)(void *),void *ctx);
#endif
