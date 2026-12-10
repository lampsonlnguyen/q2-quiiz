#ifndef Q2QUIZ_LIBRARY_H
#define Q2QUIZ_LIBRARY_H
#include "engine.h"
typedef struct qz_catalog qz_catalog;
qz_status qz_catalog_open(qz_catalog **out, const char *path);
void qz_catalog_close(qz_catalog *c);
/* Built-in, immutable music trivia. No library, SD files or network needed. */
qz_status qz_builtin_music_question(qz_rng *r,const uint64_t *exclude,size_t count,qz_question *out);
/* Synced artist facts only; Quick Play weights built-in trivia separately. */
qz_status qz_synced_music_question(qz_rng *r,const uint64_t *exclude,size_t count,qz_question *out);
qz_status qz_catalog_question(qz_catalog *c, qz_rng *r, qz_kind kind, const uint64_t *exclude, size_t count, qz_question *out);
#endif
