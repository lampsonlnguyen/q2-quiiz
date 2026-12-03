#include "q2quiz/sync.h"
#include "q2quiz/net.h"
#include <sqlite3.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <time.h>
#include <errno.h>
static int exec(sqlite3 *db,const char *sql){return sqlite3_exec(db,sql,NULL,NULL,NULL)==SQLITE_OK;}
static int put(sqlite3 *db,const char *sql,const char *a,const char *b,const char *c){
    sqlite3_stmt *s=NULL;int ok=0;
    if(sqlite3_prepare_v2(db,sql,-1,&s,NULL)==SQLITE_OK){
        if(sqlite3_bind_text(s,1,a,-1,SQLITE_TRANSIENT)==SQLITE_OK&&
           (!b||sqlite3_bind_text(s,2,b,-1,SQLITE_TRANSIENT)==SQLITE_OK)&&
           (!c||sqlite3_bind_text(s,3,c,-1,SQLITE_TRANSIENT)==SQLITE_OK))ok=sqlite3_step(s)==SQLITE_DONE;
    }
    sqlite3_finalize(s);return ok;
}
int qz_sync(const char *library,const char *cache,int (*cancel)(void *),void (*progress)(void *,unsigned,unsigned),void *ctx){
    sqlite3 *src=NULL,*dst=NULL;sqlite3_stmt *names=NULL,*checked=NULL;int result=-1;
    struct stat a,b;
    if(!library||!cache||!strcmp(library,cache)||(!stat(library,&a)&&!stat(cache,&b)&&a.st_dev==b.st_dev&&a.st_ino==b.st_ino))return -1;
    if(sqlite3_open_v2(library,&src,SQLITE_OPEN_READONLY,NULL)!=SQLITE_OK||
       sqlite3_open_v2(cache,&dst,SQLITE_OPEN_READWRITE|SQLITE_OPEN_CREATE,NULL)!=SQLITE_OK)goto done;
    sqlite3_busy_timeout(src,250);sqlite3_busy_timeout(dst,500);
    if(!exec(dst,"CREATE TABLE IF NOT EXISTS facts(mbid TEXT NOT NULL,artist TEXT NOT NULL,predicate TEXT NOT NULL,value TEXT NOT NULL,retrieved TEXT NOT NULL,license TEXT NOT NULL,PRIMARY KEY(mbid,predicate));CREATE TABLE IF NOT EXISTS lookups(artist TEXT PRIMARY KEY,checked TEXT NOT NULL);"))goto done;
    if(sqlite3_prepare_v2(src,"SELECT min(songer) FROM songtable WHERE trim(songer)<>'' GROUP BY songer COLLATE NOCASE ORDER BY songer COLLATE NOCASE",-1,&names,NULL)!=SQLITE_OK||
       sqlite3_prepare_v2(dst,"SELECT 1 FROM lookups WHERE artist=? AND checked>=date('now','-30 days')",-1,&checked,NULL)!=SQLITE_OK)goto done;
    unsigned n=0;int rc;
    while(n<25&&(rc=sqlite3_step(names))==SQLITE_ROW){
        if(cancel&&cancel(ctx)){result=1;goto done;}
        const char *name=(const char *)sqlite3_column_text(names,0);
        if(!name||!*name||strlen(name)>160)continue;
        if(sqlite3_bind_text(checked,1,name,-1,SQLITE_TRANSIENT)!=SQLITE_OK)goto done;
        int hit=sqlite3_step(checked);sqlite3_reset(checked);sqlite3_clear_bindings(checked);
        if(hit==SQLITE_ROW)continue;
        if(hit!=SQLITE_DONE)goto done;
        for(int i=0;i<11;i++){struct timespec t={0,100000000};while(nanosleep(&t,&t)&&errno==EINTR){}if(cancel&&cancel(ctx)){result=1;goto done;}}
        char *body=NULL;int http=qz_mb_fetch(name,&body,cancel,ctx);
        if(http){free(body);result=cancel&&cancel(ctx)?1:http;goto done;}
        qz_mb_fact fact;int match=qz_mb_parse(body,name,&fact);free(body);
        if(match<0)goto done;
        if(!exec(dst,"BEGIN"))goto done;
        int ok=put(dst,"DELETE FROM facts WHERE artist=? AND predicate='begin_area'",name,NULL,NULL);
        if(ok&&match)ok=put(dst,"INSERT OR REPLACE INTO facts VALUES (?,?,'begin_area',?,date('now'),'CC0')",fact.id,name,fact.area);
        if(ok)ok=put(dst,"INSERT OR REPLACE INTO lookups VALUES (?,date('now'))",name,NULL,NULL);
        if(!ok||!exec(dst,"COMMIT")){exec(dst,"ROLLBACK");goto done;}
        n++;if(progress)progress(ctx,n,25);
    }
    result=n==25||rc==SQLITE_DONE?0:-1;
done:sqlite3_finalize(checked);sqlite3_finalize(names);sqlite3_close(dst);sqlite3_close(src);return result;
}
