#include "q2quiz/library.h"
#include <assert.h>
#include <sqlite3.h>
#include <stdlib.h>
#include <string.h>
#include <stdio.h>
#include <unistd.h>
int main(int argc,char **argv){
    assert(argc==3);
    sqlite3 *db=NULL;assert(sqlite3_open(argv[1],&db)==SQLITE_OK);
    assert(sqlite3_exec(db,"CREATE TABLE songtable(name,songer,album);INSERT INTO songtable VALUES ('A','One','A'),('B','Two','B'),('C','Three','C'),('D','Four','D');",0,0,0)==SQLITE_OK);
    sqlite3_close(db);
    assert(setenv("QUIIZ_FACTS",argv[2],1)==0);
    qz_catalog *c=NULL;assert(qz_catalog_open(&c,argv[1])==QZ_OK);
    qz_question q;qz_rng r={1};
    assert(qz_catalog_question(c,&r,QZ_FACT,NULL,0,&q)==QZ_OK);
    assert(q.kind==QZ_FACT&&!q.audio_path[0]);
    assert(qz_catalog_question(NULL,&r,QZ_FACT,NULL,0,&q)==QZ_OK);
    assert(qz_catalog_question(c,&r,QZ_ARTIST,NULL,0,&q)==QZ_OK);
    assert(sqlite3_open(argv[2],&db)==SQLITE_OK);
    assert(sqlite3_exec(db,"CREATE TABLE facts(artist,value,predicate,license);INSERT INTO facts VALUES ('One','City A','begin_area','CC0'),('Two','City B','begin_area','CC0'),('Three','City C','begin_area','CC0'),('Four','City D','begin_area','CC0');",0,0,0)==SQLITE_OK);
    sqlite3_close(db);
    assert(qz_catalog_question(c,&r,QZ_FACT,NULL,0,&q)==QZ_OK);
    int got_synced=0,got_builtin=0;
    for(unsigned i=0;i<100;i++){assert(qz_catalog_question(c,&r,QZ_FACT,NULL,0,&q)==QZ_OK);if(strstr(q.prompt,"Where did"))got_synced=1;else got_builtin=1;}
    assert(got_synced&&got_builtin);
    char pack[1024];assert(snprintf(pack,sizeof pack,"%s.pack",argv[2])<(int)sizeof pack);
    assert(!setenv("QUIIZ_PACK",pack,1));
    assert(qz_catalog_question(c,&r,QZ_MOVIE,NULL,0,&q)==QZ_UNAVAILABLE);
    assert(qz_catalog_question(c,&r,QZ_ARTIST,NULL,0,&q)==QZ_OK);
    FILE *bad=fopen(pack,"wb");assert(bad);assert(fputs("broken database",bad)>=0);assert(!fclose(bad));
    assert(qz_catalog_question(c,&r,QZ_ENTERTAINMENT,NULL,0,&q)!=QZ_OK);
    assert(qz_catalog_question(c,&r,QZ_ALBUM,NULL,0,&q)==QZ_OK);
    assert(!unlink(pack));
    assert(sqlite3_open(pack,&db)==SQLITE_OK);
    assert(sqlite3_exec(db,"PRAGMA user_version=1; CREATE TABLE questions(id INTEGER PRIMARY KEY,category,prompt,answer,wrong1,wrong2,wrong3); INSERT INTO questions VALUES(1,'movie','Movie?','A','B','C','D'),(2,'tv','TV?','E','F','G','H'),(3,'geography','Geo?','I','J','K','L');",0,0,0)==SQLITE_OK);
    sqlite3_close(db);
    assert(qz_catalog_question(NULL,&r,QZ_MOVIE,NULL,0,&q)==QZ_OK);
    assert(!strcmp(q.choices[q.correct],"A"));
    uint64_t id=q.id;
    assert(qz_catalog_question(NULL,&r,QZ_MOVIE,&id,1,&q)==QZ_EMPTY);
    assert(qz_catalog_question(NULL,&r,QZ_TV,NULL,0,&q)==QZ_OK);
    assert(!strcmp(q.choices[q.correct],"E"));
    assert(qz_catalog_question(NULL,&r,QZ_GEOGRAPHY,NULL,0,&q)==QZ_OK);
    assert(!strcmp(q.choices[q.correct],"I"));
    assert(qz_catalog_question(NULL,&r,QZ_SCIENCE,NULL,0,&q)==QZ_EMPTY);
    assert(qz_catalog_question(NULL,&r,QZ_ALL_TRIVIA,NULL,0,&q)==QZ_OK);
    assert(!unlink(pack));
    qz_catalog_close(c);return 0;
}
