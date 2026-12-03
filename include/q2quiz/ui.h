#ifndef Q2QUIZ_UI_H
#define Q2QUIZ_UI_H
#include "library.h"
typedef enum { UI_MENU, UI_QUESTION, UI_FEEDBACK, UI_RESULT, UI_ERROR, UI_SYNC_CONSENT, UI_SYNC_RUNNING, UI_SYNC_RESULT } qz_view;
typedef struct {
    qz_catalog *catalog; qz_rng rng; qz_session session; qz_question question;
    uint64_t ids[QZ_MAX_ROUND]; size_t count; qz_view view;
    unsigned selected, menu, elapsed, started; int wheel, quit, practice;
    qz_kind kind; char message[128];
} qz_ui;
void qz_ui_init(qz_ui *u,qz_catalog *catalog,uint64_t seed);
void qz_ui_input(qz_ui *u,const char *message,unsigned now);
void qz_ui_skip(qz_ui *u,unsigned now);
void qz_ui_tick(qz_ui *u,unsigned now);
#endif
