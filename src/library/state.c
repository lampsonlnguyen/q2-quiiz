#include "q2quiz/state.h"
#include <sqlite3.h>
#include <string.h>
static int valid(unsigned d,unsigned n,unsigned v){return d<3&&(n==5||n==10||n==20)&&v<3;}
static int open_state(const char *path,sqlite3 **db){
    if(sqlite3_open_v2(path,db,SQLITE_OPEN_READWRITE|SQLITE_OPEN_CREATE,NULL)!=SQLITE_OK)return 0;
    sqlite3_busy_timeout(*db,250);
    return sqlite3_exec(*db,"CREATE TABLE IF NOT EXISTS settings(id INTEGER PRIMARY KEY CHECK(id=1),difficulty INTEGER NOT NULL,length INTEGER NOT NULL,variety INTEGER NOT NULL);CREATE TABLE IF NOT EXISTS records(kind INTEGER,difficulty INTEGER,length INTEGER,variety INTEGER,points INTEGER,correct INTEGER,played INTEGER,PRIMARY KEY(kind,difficulty,length,variety));",NULL,NULL,NULL)==SQLITE_OK;
}
int qz_settings_load(const char *path,qz_ui *u){
    sqlite3 *db=NULL;sqlite3_stmt *s=NULL;int ok=0;
    if(!open_state(path,&db))goto done;
    if(sqlite3_prepare_v2(db,"SELECT difficulty,length,variety FROM settings WHERE id=1",-1,&s,NULL)!=SQLITE_OK)goto done;
    int rc=sqlite3_step(s);
    if(rc==SQLITE_DONE){ok=1;goto done;}
    if(rc==SQLITE_ROW){
        unsigned d=(unsigned)sqlite3_column_int(s,0),n=(unsigned)sqlite3_column_int(s,1),v=(unsigned)sqlite3_column_int(s,2);
        if(valid(d,n,v)){u->difficulty=(qz_difficulty)d;u->round_length=n;u->variety=v;ok=1;}
    }
done:sqlite3_finalize(s);sqlite3_close(db);return ok?0:-1;
}
int qz_settings_save(const char *path,const qz_ui *u){
    sqlite3 *db=NULL;sqlite3_stmt *s=NULL;int ok=0;
    if(!valid(u->difficulty,u->round_length,u->variety)||!open_state(path,&db))goto done;
    if(sqlite3_prepare_v2(db,"INSERT OR REPLACE INTO settings VALUES (1,?,?,?)",-1,&s,NULL)!=SQLITE_OK)goto done;
    sqlite3_bind_int(s,1,u->difficulty);sqlite3_bind_int(s,2,(int)u->round_length);sqlite3_bind_int(s,3,(int)u->variety);
    ok=sqlite3_step(s)==SQLITE_DONE;
done:sqlite3_finalize(s);sqlite3_close(db);return ok?0:-1;
}
static void key(sqlite3_stmt *s,qz_kind kind,unsigned d,unsigned n,unsigned v){
    sqlite3_bind_int(s,1,kind);sqlite3_bind_int(s,2,(int)d);sqlite3_bind_int(s,3,(int)n);sqlite3_bind_int(s,4,(int)v);
}
int qz_record_load(const char *path,qz_kind kind,unsigned d,unsigned n,unsigned v,qz_record *out){
    sqlite3 *db=NULL;sqlite3_stmt *s=NULL;int ok=0;memset(out,0,sizeof *out);
    if(!valid(d,n,v)||!open_state(path,&db))goto done;
    if(sqlite3_prepare_v2(db,"SELECT points,correct,played FROM records WHERE kind=? AND difficulty=? AND length=? AND variety=?",-1,&s,NULL)!=SQLITE_OK)goto done;
    key(s,kind,d,n,v);int rc=sqlite3_step(s);
    if(rc==SQLITE_DONE)ok=1;
    else if(rc==SQLITE_ROW){
        int p=sqlite3_column_int(s,0),c=sqlite3_column_int(s,1),r=sqlite3_column_int(s,2);
        if(p>=0&&p<=5000&&c>=0&&c<=(int)n&&r>=0){out->points=(unsigned)p;out->correct=(unsigned)c;out->played=(unsigned)r;ok=1;}
    }
done:sqlite3_finalize(s);sqlite3_close(db);return ok?0:-1;
}
int qz_record_save(const char *path,const qz_ui *u){
    if(u->practice||u->session.answered!=u->session.limit)return 0;
    sqlite3 *db=NULL;sqlite3_stmt *s=NULL;int ok=0;
    unsigned n=u->session.limit,d=u->difficulty,v=u->variety;
    if(!valid(d,n,v)||u->kind>QZ_ENTERTAINMENT||u->session.score>5000||u->session.correct>n||!open_state(path,&db))goto done;
    if(sqlite3_exec(db,"BEGIN IMMEDIATE",NULL,NULL,NULL)!=SQLITE_OK)goto done;
    if(sqlite3_prepare_v2(db,"INSERT OR IGNORE INTO records VALUES (?,?,?,?,0,0,0)",-1,&s,NULL)!=SQLITE_OK)goto rollback;
    key(s,u->kind,d,n,v);if(sqlite3_step(s)!=SQLITE_DONE)goto rollback;
    sqlite3_finalize(s);s=NULL;
    if(sqlite3_prepare_v2(db,"UPDATE records SET points=max(points,?5),correct=max(correct,?6),played=min(2147483647,played+1) WHERE kind=?1 AND difficulty=?2 AND length=?3 AND variety=?4",-1,&s,NULL)!=SQLITE_OK)goto rollback;
    key(s,u->kind,d,n,v);sqlite3_bind_int(s,5,(int)u->session.score);sqlite3_bind_int(s,6,(int)u->session.correct);
    if(sqlite3_step(s)!=SQLITE_DONE)goto rollback;
    sqlite3_finalize(s);s=NULL;
    if(sqlite3_exec(db,"COMMIT",NULL,NULL,NULL)!=SQLITE_OK)goto rollback;
    ok=1;goto done;
rollback:sqlite3_finalize(s);s=NULL;sqlite3_exec(db,"ROLLBACK",NULL,NULL,NULL);
done:sqlite3_finalize(s);sqlite3_close(db);return ok?0:-1;
}
