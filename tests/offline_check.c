#include "q2quiz/library.h"
#include <assert.h>
#include <sqlite3.h>
#include <stdlib.h>
#include <string.h>
int main(int argc,char **argv){
    assert(argc==3);
    sqlite3 *db=NULL;assert(sqlite3_open(argv[1],&db)==SQLITE_OK);
    assert(sqlite3_exec(db,"CREATE TABLE songtable(name,songer,album);INSERT INTO songtable VALUES ('A','One','A'),('B','Two','B'),('C','Three','C'),('D','Four','D');",0,0,0)==SQLITE_OK);
    sqlite3_close(db);
    assert(setenv("QUIIZ_FACTS",argv[2],1)==0);
    qz_catalog *c=NULL;assert(qz_catalog_open(&c,argv[1])==QZ_OK);
    qz_question q;qz_rng r={1};
    assert(qz_catalog_question(c,&r,QZ_FACT,NULL,0,&q)==QZ_UNAVAILABLE);
    assert(qz_catalog_question(c,&r,QZ_ARTIST,NULL,0,&q)==QZ_OK);
    assert(sqlite3_open(argv[2],&db)==SQLITE_OK);
    assert(sqlite3_exec(db,"CREATE TABLE facts(artist,value,predicate,license);INSERT INTO facts VALUES ('One','City A','begin_area','CC0'),('Two','City B','begin_area','CC0'),('Three','City C','begin_area','CC0'),('Four','City D','begin_area','CC0');",0,0,0)==SQLITE_OK);
    sqlite3_close(db);
    assert(qz_catalog_question(c,&r,QZ_FACT,NULL,0,&q)==QZ_OK);
    assert(strstr(q.prompt,"Where did"));
    qz_catalog_close(c);return 0;
}
