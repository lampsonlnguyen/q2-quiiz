#include "q2quiz/state.h"
#include "q2quiz/pack.h"
#include <sqlite3.h>
#include <string.h>
static int valid(unsigned d,unsigned n,unsigned v){return d<3&&(n==5||n==10||n==20)&&v<3;}
static int open_state(const char *path,sqlite3 **db){
    if(sqlite3_open_v2(path,db,SQLITE_OPEN_READWRITE|SQLITE_OPEN_CREATE,NULL)!=SQLITE_OK)return 0;
    sqlite3_busy_timeout(*db,250);
    return sqlite3_exec(*db,"CREATE TABLE IF NOT EXISTS settings(id INTEGER PRIMARY KEY CHECK(id=1),difficulty INTEGER NOT NULL,length INTEGER NOT NULL,variety INTEGER NOT NULL);CREATE TABLE IF NOT EXISTS records(kind INTEGER,difficulty INTEGER,length INTEGER,variety INTEGER,points INTEGER,correct INTEGER,played INTEGER,PRIMARY KEY(kind,difficulty,length,variety));CREATE TABLE IF NOT EXISTS preferences(id INTEGER PRIMARY KEY CHECK(id=1),sound INTEGER NOT NULL);CREATE TABLE IF NOT EXISTS soundtrack(id INTEGER PRIMARY KEY CHECK(id=1),enabled INTEGER NOT NULL);CREATE TABLE IF NOT EXISTS lifetime(id INTEGER PRIMARY KEY CHECK(id=1),rounds INTEGER NOT NULL,answered INTEGER NOT NULL,correct INTEGER NOT NULL,perfect INTEGER NOT NULL,streak INTEGER NOT NULL,typed INTEGER NOT NULL,points INTEGER NOT NULL);CREATE TABLE IF NOT EXISTS daily(day INTEGER PRIMARY KEY,kind INTEGER NOT NULL,points INTEGER NOT NULL,correct INTEGER NOT NULL);",NULL,NULL,NULL)==SQLITE_OK;
}
int qz_settings_load(const char *path,qz_ui *u){
    sqlite3 *db=NULL;sqlite3_stmt *s=NULL;int ok=0;
    if(!open_state(path,&db))goto done;
    if(sqlite3_prepare_v2(db,"SELECT difficulty,length,variety FROM settings WHERE id=1",-1,&s,NULL)!=SQLITE_OK)goto done;
    int rc=sqlite3_step(s);
    if(rc==SQLITE_DONE)ok=1;
    if(rc==SQLITE_ROW){
        unsigned d=(unsigned)sqlite3_column_int(s,0),n=(unsigned)sqlite3_column_int(s,1),v=(unsigned)sqlite3_column_int(s,2);
        if(valid(d,n,v)){u->difficulty=(qz_difficulty)d;u->round_length=n;u->variety=v;ok=1;}
    }
    sqlite3_finalize(s);s=NULL;
    if(ok&&sqlite3_prepare_v2(db,"SELECT sound FROM preferences WHERE id=1",-1,&s,NULL)==SQLITE_OK&&sqlite3_step(s)==SQLITE_ROW){int sound=sqlite3_column_int(s,0);if(sound==0||sound==1)u->sound=(unsigned)sound;}
    sqlite3_finalize(s);s=NULL;
    if(ok&&sqlite3_prepare_v2(db,"SELECT enabled FROM soundtrack WHERE id=1",-1,&s,NULL)==SQLITE_OK&&sqlite3_step(s)==SQLITE_ROW){int enabled=sqlite3_column_int(s,0);if(enabled==0||enabled==1)u->soundtrack=(unsigned)enabled;}
done:sqlite3_finalize(s);sqlite3_close(db);return ok?0:-1;
}
int qz_settings_save(const char *path,const qz_ui *u){
    sqlite3 *db=NULL;sqlite3_stmt *s=NULL;int ok=0;
    if(!valid(u->difficulty,u->round_length,u->variety)||!open_state(path,&db))goto done;
    if(sqlite3_prepare_v2(db,"INSERT OR REPLACE INTO settings VALUES (1,?,?,?)",-1,&s,NULL)!=SQLITE_OK)goto done;
    sqlite3_bind_int(s,1,u->difficulty);sqlite3_bind_int(s,2,(int)u->round_length);sqlite3_bind_int(s,3,(int)u->variety);
    ok=sqlite3_step(s)==SQLITE_DONE;
    sqlite3_finalize(s);s=NULL;
    if(ok){ok=sqlite3_prepare_v2(db,"INSERT OR REPLACE INTO preferences VALUES (1,?)",-1,&s,NULL)==SQLITE_OK;
        if(ok){sqlite3_bind_int(s,1,!!u->sound);ok=sqlite3_step(s)==SQLITE_DONE;}}
    sqlite3_finalize(s);s=NULL;
    if(ok){ok=sqlite3_prepare_v2(db,"INSERT OR REPLACE INTO soundtrack VALUES (1,?)",-1,&s,NULL)==SQLITE_OK;
        if(ok){sqlite3_bind_int(s,1,!!u->soundtrack);ok=sqlite3_step(s)==SQLITE_DONE;}}
done:sqlite3_finalize(s);sqlite3_close(db);return ok?0:-1;
}
/* Preserve existing official and library record keys. Community slots occupy disjoint key ranges. */
/* Quick Play mixes every type; kind QZ_KIND_COUNT stores its record at a key
 * past all kind/slot combinations (max 15+4*256) and below survival (4096). */
#define QZ_MIX_RECORD 2048
static int record_kind(qz_kind kind,unsigned slot){return kind==QZ_KIND_COUNT?QZ_MIX_RECORD:(int)kind+(kind>=QZ_MOVIE?(int)slot*256:0);}
static void key(sqlite3_stmt *s,int kind,unsigned d,unsigned n,unsigned v){
    sqlite3_bind_int(s,1,kind);sqlite3_bind_int(s,2,(int)d);sqlite3_bind_int(s,3,(int)n);sqlite3_bind_int(s,4,(int)v);
}
int qz_record_load_slot(const char *path,qz_kind kind,unsigned d,unsigned n,unsigned v,unsigned slot,qz_record *out){
    sqlite3 *db=NULL;sqlite3_stmt *s=NULL;int ok=0;memset(out,0,sizeof *out);
    if(!valid(d,n,v)||kind<0||kind>QZ_KIND_COUNT||slot>=QZ_PACK_SLOTS||!open_state(path,&db))goto done;
    if(sqlite3_prepare_v2(db,"SELECT points,correct,played FROM records WHERE kind=? AND difficulty=? AND length=? AND variety=?",-1,&s,NULL)!=SQLITE_OK)goto done;
    key(s,record_kind(kind,slot),d,n,v);int rc=sqlite3_step(s);
    if(rc==SQLITE_DONE)ok=1;
    else if(rc==SQLITE_ROW){
        int p=sqlite3_column_int(s,0),c=sqlite3_column_int(s,1),r=sqlite3_column_int(s,2);
        if(p>=0&&p<=5000&&c>=0&&c<=(int)n&&r>=0){out->points=(unsigned)p;out->correct=(unsigned)c;out->played=(unsigned)r;ok=1;}
    }
done:sqlite3_finalize(s);sqlite3_close(db);return ok?0:-1;
}
int qz_record_load(const char *path,qz_kind kind,unsigned d,unsigned n,unsigned v,qz_record *out){return qz_record_load_slot(path,kind,d,n,v,0,out);}
/* Update lifetime counters inside the same transaction as the score record. */
static int stats_add(sqlite3 *db,const qz_ui *u){
    if(sqlite3_exec(db,"INSERT OR IGNORE INTO lifetime VALUES (1,0,0,0,0,0,0,0)",NULL,NULL,NULL)!=SQLITE_OK)return 0;
    sqlite3_stmt *s=NULL;int ok=0;
    if(sqlite3_prepare_v2(db,"UPDATE lifetime SET rounds=min(2147483647,rounds+1),answered=min(2147483647,answered+?1),correct=min(2147483647,correct+?2),perfect=min(2147483647,perfect+?3),streak=max(streak,?4),typed=min(2147483647,typed+?5),points=min(2147483647,points+?6) WHERE id=1",-1,&s,NULL)==SQLITE_OK){
        sqlite3_bind_int(s,1,(int)u->session.answered);sqlite3_bind_int(s,2,(int)u->session.correct);
        sqlite3_bind_int(s,3,u->session.correct==u->session.limit);
        sqlite3_bind_int(s,4,(int)(u->peak_streak>u->session.correct?u->session.correct:u->peak_streak));
        sqlite3_bind_int(s,5,(int)(u->typed_correct>u->session.correct?u->session.correct:u->typed_correct));
        sqlite3_bind_int(s,6,(int)u->session.score);
        ok=sqlite3_step(s)==SQLITE_DONE;
    }
    sqlite3_finalize(s);return ok;
}
int qz_record_save(const char *path,const qz_ui *u){
    if(u->daily||u->practice||u->survival||u->multiplayer||u->session.answered!=u->session.limit)return 0;
    sqlite3 *db=NULL;sqlite3_stmt *s=NULL;int ok=0;
    unsigned n=u->session.limit,d=u->difficulty,v=u->variety;
    if(!valid(d,n,v)||u->kind<0||u->kind>=QZ_KIND_COUNT||u->active_pack>=QZ_PACK_SLOTS||u->session.score>5000||u->session.correct>n||!open_state(path,&db))goto done;
    if(sqlite3_exec(db,"BEGIN IMMEDIATE",NULL,NULL,NULL)!=SQLITE_OK)goto done;
    if(sqlite3_prepare_v2(db,"INSERT OR IGNORE INTO records VALUES (?,?,?,?,0,0,0)",-1,&s,NULL)!=SQLITE_OK)goto rollback;
    key(s,record_kind(u->mix?QZ_KIND_COUNT:u->kind,u->active_pack),d,n,v);if(sqlite3_step(s)!=SQLITE_DONE)goto rollback;
    sqlite3_finalize(s);s=NULL;
    if(sqlite3_prepare_v2(db,"UPDATE records SET points=max(points,?5),correct=max(correct,?6),played=min(2147483647,played+1) WHERE kind=?1 AND difficulty=?2 AND length=?3 AND variety=?4",-1,&s,NULL)!=SQLITE_OK)goto rollback;
    key(s,record_kind(u->mix?QZ_KIND_COUNT:u->kind,u->active_pack),d,n,v);sqlite3_bind_int(s,5,(int)u->session.score);sqlite3_bind_int(s,6,(int)u->session.correct);
    if(sqlite3_step(s)!=SQLITE_DONE)goto rollback;
    sqlite3_finalize(s);s=NULL;
    if(!stats_add(db,u)||sqlite3_exec(db,"COMMIT",NULL,NULL,NULL)!=SQLITE_OK)goto rollback;
    ok=1;goto done;
rollback:sqlite3_finalize(s);s=NULL;sqlite3_exec(db,"ROLLBACK",NULL,NULL,NULL);
done:sqlite3_finalize(s);sqlite3_close(db);return ok?0:-1;
}

/* Survival records use a separate key range and never update ordinary achievements. */
int qz_survival_load(const char *path,qz_kind kind,unsigned d,unsigned v,unsigned slot,qz_record *out){
    sqlite3 *db=NULL;sqlite3_stmt *s=NULL;int ok=0;memset(out,0,sizeof *out);
    if(!valid(d,20,v)||kind<0||kind>=QZ_KIND_COUNT||slot>=QZ_PACK_SLOTS||!open_state(path,&db))goto done;
    if(sqlite3_prepare_v2(db,"SELECT points,correct,played FROM records WHERE kind=? AND difficulty=? AND length=? AND variety=?",-1,&s,NULL)!=SQLITE_OK)goto done;
    key(s,4096+record_kind(kind,slot),d,20,v);
    int rc=sqlite3_step(s);
    if(rc==SQLITE_DONE)ok=1;
    else if(rc==SQLITE_ROW){int p=sqlite3_column_int(s,0),c=sqlite3_column_int(s,1),r=sqlite3_column_int(s,2);
        if(p>=0&&p<=5000&&c>=0&&c<=20&&r>=0){*out=(qz_record){(unsigned)p,(unsigned)c,(unsigned)r};ok=1;}}
done:sqlite3_finalize(s);sqlite3_close(db);return ok?0:-1;
}
int qz_survival_save(const char *path,const qz_ui *u){
    if(!u->survival||u->practice||u->multiplayer||!u->session.answered)return 0;
    sqlite3 *db=NULL;sqlite3_stmt *s=NULL;int ok=0;
    if(u->view!=UI_RESULT||!valid(u->difficulty,20,u->variety)||u->kind<0||u->kind>=QZ_KIND_COUNT||u->active_pack>=QZ_PACK_SLOTS||u->session.answered>20||u->session.correct>u->session.answered||u->session.score>5000||!open_state(path,&db))goto done;
    if(sqlite3_exec(db,"BEGIN IMMEDIATE",NULL,NULL,NULL)!=SQLITE_OK)goto done;
    int k=4096+record_kind(u->kind,u->active_pack);
    if(sqlite3_prepare_v2(db,"INSERT OR IGNORE INTO records VALUES (?,?,?,?,0,0,0)",-1,&s,NULL)!=SQLITE_OK)goto rollback;
    key(s,k,u->difficulty,20,u->variety);if(sqlite3_step(s)!=SQLITE_DONE)goto rollback;
    sqlite3_finalize(s);s=NULL;
    if(sqlite3_prepare_v2(db,"UPDATE records SET points=max(points,?5),correct=max(correct,?6),played=min(2147483647,played+1) WHERE kind=?1 AND difficulty=?2 AND length=?3 AND variety=?4",-1,&s,NULL)!=SQLITE_OK)goto rollback;
    key(s,k,u->difficulty,20,u->variety);sqlite3_bind_int(s,5,(int)u->session.score);sqlite3_bind_int(s,6,(int)u->session.correct);
    if(sqlite3_step(s)!=SQLITE_DONE)goto rollback;
    sqlite3_finalize(s);s=NULL;
    if(sqlite3_exec(db,"COMMIT",NULL,NULL,NULL)!=SQLITE_OK)goto rollback;
    ok=1;goto done;
rollback:sqlite3_finalize(s);s=NULL;sqlite3_exec(db,"ROLLBACK",NULL,NULL,NULL);
done:sqlite3_finalize(s);sqlite3_close(db);return ok?0:-1;
}
int qz_daily_load(const char *path,qz_ui *u){
    sqlite3 *db=NULL;sqlite3_stmt *s=NULL;int ok=0;
    u->daily_done=0;u->daily_points=0;u->daily_correct=0;u->daily_available=0;
    if(!u->day||!open_state(path,&db))goto done;
    if(sqlite3_prepare_v2(db,"SELECT kind,points,correct FROM daily WHERE day=?",-1,&s,NULL)!=SQLITE_OK)goto done;
    sqlite3_bind_int64(s,1,u->day);int rc=sqlite3_step(s);
    if(rc==SQLITE_DONE)ok=1;
    else if(rc==SQLITE_ROW){
        int kind=sqlite3_column_int(s,0),points=sqlite3_column_int(s,1),correct=sqlite3_column_int(s,2);
        if((kind==QZ_ARTIST||kind==QZ_ENTERTAINMENT||kind==QZ_FACT)&&points>=0&&points<=2500&&correct>=0&&correct<=10){
            u->daily_kind=(qz_kind)kind;u->daily_done=1;u->daily_points=(unsigned)points;u->daily_correct=(unsigned)correct;ok=1;
        }
    }
done:sqlite3_finalize(s);sqlite3_close(db);u->daily_available=(unsigned)ok;return ok?0:-1;
}
int qz_daily_save(const char *path,const qz_ui *u){
    if(!u->daily||u->practice||u->session.answered!=10)return 0;
    sqlite3 *db=NULL;sqlite3_stmt *s=NULL;int ok=0;
    if(!u->day||u->session.limit!=10||u->session.score>2500||u->session.correct>10||
       (u->kind!=QZ_ARTIST&&u->kind!=QZ_ENTERTAINMENT&&u->kind!=QZ_FACT)||!open_state(path,&db))goto done;
    if(sqlite3_exec(db,"BEGIN IMMEDIATE",NULL,NULL,NULL)!=SQLITE_OK)goto done;
    if(sqlite3_prepare_v2(db,"INSERT OR IGNORE INTO daily VALUES (?,?,?,?)",-1,&s,NULL)!=SQLITE_OK)goto daily_rollback;
    sqlite3_bind_int64(s,1,u->day);sqlite3_bind_int(s,2,u->kind);sqlite3_bind_int(s,3,(int)u->session.score);sqlite3_bind_int(s,4,(int)u->session.correct);
    if(sqlite3_step(s)!=SQLITE_DONE)goto daily_rollback;
    int inserted=sqlite3_changes(db);
    sqlite3_finalize(s);s=NULL;
    if((inserted&&!stats_add(db,u))||sqlite3_exec(db,"COMMIT",NULL,NULL,NULL)!=SQLITE_OK)goto daily_rollback;
    ok=1;goto done;
daily_rollback:sqlite3_finalize(s);s=NULL;sqlite3_exec(db,"ROLLBACK",NULL,NULL,NULL);
done:sqlite3_finalize(s);sqlite3_close(db);return ok?0:-1;
}
int qz_stats_load(const char *path,qz_stats *out){
    sqlite3 *db=NULL;sqlite3_stmt *s=NULL;int ok=0;memset(out,0,sizeof *out);
    if(!open_state(path,&db))goto done;
    if(sqlite3_prepare_v2(db,"SELECT rounds,answered,correct,perfect,streak,typed,points FROM lifetime WHERE id=1",-1,&s,NULL)!=SQLITE_OK)goto done;
    int rc=sqlite3_step(s);
    if(rc==SQLITE_ROW){
        unsigned v[7];for(int i=0;i<7;i++){sqlite3_int64 x=sqlite3_column_int64(s,i);if(x<0||x>2147483647)goto done;v[i]=(unsigned)x;}
        *out=(qz_stats){.rounds=v[0],.answered=v[1],.correct=v[2],.perfect=v[3],.streak=v[4],.typed=v[5],.points=v[6]};
    }else if(rc!=SQLITE_DONE)goto done;
    sqlite3_finalize(s);s=NULL;
    if(sqlite3_prepare_v2(db,"SELECT count(*) FROM daily",-1,&s,NULL)!=SQLITE_OK||sqlite3_step(s)!=SQLITE_ROW)goto done;
    out->daily=(unsigned)sqlite3_column_int(s,0);ok=1;
done:sqlite3_finalize(s);sqlite3_close(db);return ok?0:-1;
}
unsigned qz_achievements(const qz_stats *s){
    return (s->rounds>=1?1u:0u)|(s->perfect>=1?2u:0u)|(s->streak>=5?4u:0u)|
           (s->correct>=100?8u:0u)|(s->typed>=10?16u:0u)|(s->daily>=7?32u:0u)|(s->rounds>=50?64u:0u);
}

