#ifndef Q2QUIZ_ENGINE_H
#define Q2QUIZ_ENGINE_H
#include <stdint.h>
#include <stddef.h>
#define QZ_TEXT 512
#define QZ_MAX_ROUND 20
typedef enum { QZ_OK, QZ_EMPTY, QZ_UNAVAILABLE, QZ_CANCELLED, QZ_INVALID, QZ_IO, QZ_BUSY } qz_status;
typedef enum { QZ_ARTIST, QZ_ALBUM, QZ_TITLE, QZ_AUDIO_ARTIST, QZ_AUDIO_ALBUM, QZ_COVER, QZ_FACT, QZ_MOVIE, QZ_TV, QZ_ENTERTAINMENT, QZ_GENERAL, QZ_GEOGRAPHY, QZ_HISTORY, QZ_SCIENCE, QZ_SPORTS, QZ_ALL_TRIVIA, QZ_KIND_COUNT } qz_kind;
typedef struct { uint64_t id; qz_kind kind; char prompt[QZ_TEXT]; char choices[4][QZ_TEXT]; unsigned correct; char audio_path[1024]; unsigned audio_offset; char cover_path[1024]; int cover_embedded; } qz_question;
typedef struct { uint64_t state; } qz_rng;
uint32_t qz_random(qz_rng *r, uint32_t bound);
typedef struct { unsigned limit, answered, correct, score, streak; int practice; } qz_session;
qz_status qz_session_init(qz_session *s, unsigned limit, int practice);
qz_status qz_answer(qz_session *s, const qz_question *q, unsigned choice, unsigned elapsed_ms, unsigned duration_ms);
#endif
