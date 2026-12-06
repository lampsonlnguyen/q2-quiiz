#ifndef Q2QUIZ_PACK_H
#define Q2QUIZ_PACK_H
typedef struct {unsigned movies,tv,bytes,other;} qz_pack_info;
int qz_pack_validate(const char *path,qz_pack_info *info);
int qz_pack_install(const char *source,const char *dest);
int qz_pack_remove(const char *path);
int qz_pack_validate_cancel(const char *path,qz_pack_info *info,int (*cancel)(void *),void *ctx);
/* Slot 0 is the existing official database; 1–4 are independent community packs. */
#define QZ_PACK_SLOTS 5
int qz_pack_slot_path(char *out,unsigned size,const char *dir,unsigned slot);
unsigned qz_pack_slot_load(const char *dir);
int qz_pack_slot_save(const char *dir,unsigned slot);
#endif

