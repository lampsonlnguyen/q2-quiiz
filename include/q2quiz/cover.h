#ifndef Q2QUIZ_COVER_H
#define Q2QUIZ_COVER_H
#include <stdint.h>
#include <sys/types.h>
#define QZ_COVER_SIZE 112
typedef struct {pid_t pid;int fd,state;unsigned start,used;uint8_t rgb[QZ_COVER_SIZE*QZ_COVER_SIZE*3];} qz_cover;
int qz_cover_begin(qz_cover *c,const char *path,int embedded,unsigned now);
void qz_cover_tick(qz_cover *c,unsigned now);
void qz_cover_stop(qz_cover *c);
#endif
