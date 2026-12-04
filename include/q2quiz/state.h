#ifndef Q2QUIZ_STATE_H
#define Q2QUIZ_STATE_H
#include "ui.h"
typedef struct {unsigned points,correct,played;} qz_record;
int qz_settings_load(const char *path,qz_ui *u);
int qz_settings_save(const char *path,const qz_ui *u);
int qz_record_load(const char *path,qz_kind kind,unsigned difficulty,unsigned length,unsigned variety,qz_record *out);
int qz_record_save(const char *path,const qz_ui *u);
int qz_daily_load(const char *path,qz_ui *u);
int qz_daily_save(const char *path,const qz_ui *u);
#endif
