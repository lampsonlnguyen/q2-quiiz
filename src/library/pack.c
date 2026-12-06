#include "q2quiz/pack.h"
#include <sqlite3.h>
#include <sys/stat.h>
#include <unistd.h>
#include <fcntl.h>
#include <stdlib.h>
#include <stdio.h>
#include <string.h>
#include <strings.h>
#include <errno.h>
#define MAX_BYTES (32u*1024u*1024u)
static int bounded(const char *path,struct stat *st){
    return !lstat(path,st)&&S_ISREG(st->st_mode)&&st->st_size>0&&st->st_size<=MAX_BYTES;
}
static int plain(const unsigned char *s,int n,int max){
    if(!s||n<1||n>max||strlen((const char*)s)!=(size_t)n)return 0;
    for(int i=0;i<n;i++)if(s[i]<32||s[i]==127)return 0;
    return 1;
}
static int source_ok(const char *s){
    const char prefix[]="https://www.wikidata.org/wiki/Q";
    if(strncmp(s,prefix,sizeof prefix-1))return 0;
    s+=sizeof prefix-1;
    if(*s<'1'||*s>'9')return 0;
    for(;*s;s++)if(*s<'0'||*s>'9')return 0;
    return 1;
}
typedef struct {unsigned steps;int (*cancel)(void *);void *ctx;} validation_budget;
static int budget(void *ctx){validation_budget *b=ctx;return ++b->steps>100000||(b->cancel&&b->cancel(b->ctx));}
int qz_pack_validate_cancel(const char *path,qz_pack_info *info,int (*cancel)(void *),void *ctx){
    struct stat st;sqlite3 *db=NULL;sqlite3_stmt *s=NULL;int ok=0,rc;validation_budget steps={.cancel=cancel,.ctx=ctx};
    qz_pack_info out={0};
    if(info)*info=out;
    if((cancel&&cancel(ctx))||!bounded(path,&st))return -1;
    if(sqlite3_open_v2(path,&db,SQLITE_OPEN_READONLY,NULL)!=SQLITE_OK)goto done;
    sqlite3_busy_timeout(db,100);
    sqlite3_progress_handler(db,1000,budget,&steps);
    if(sqlite3_prepare_v2(db,"PRAGMA user_version",-1,&s,NULL)!=SQLITE_OK||sqlite3_step(s)!=SQLITE_ROW||sqlite3_column_int(s,0)!=1)goto done;
    sqlite3_finalize(s);s=NULL;
    if(sqlite3_prepare_v2(db,"SELECT type FROM sqlite_master WHERE name='questions'",-1,&s,NULL)!=SQLITE_OK||sqlite3_step(s)!=SQLITE_ROW||strcmp((const char*)sqlite3_column_text(s,0),"table"))goto done;
    sqlite3_finalize(s);s=NULL;
    if(sqlite3_prepare_v2(db,"PRAGMA quick_check(1)",-1,&s,NULL)!=SQLITE_OK||sqlite3_step(s)!=SQLITE_ROW||strcmp((const char*)sqlite3_column_text(s,0),"ok"))goto done;
    sqlite3_finalize(s);s=NULL;
    if(sqlite3_prepare_v2(db,"SELECT id,category,prompt,answer,wrong1,wrong2,wrong3,source,license FROM questions ORDER BY id",-1,&s,NULL)!=SQLITE_OK)goto done;
    sqlite3_int64 previous=0;
    while((rc=sqlite3_step(s))==SQLITE_ROW){
        if(cancel&&cancel(ctx))goto done;
        sqlite3_int64 id=sqlite3_column_int64(s,0);
        if(sqlite3_column_type(s,0)!=SQLITE_INTEGER||id<=previous||id>0x0fffffffffffffffLL||out.movies+out.tv+out.other>=50000)goto done;
        previous=id;
        for(int i=1;i<9;i++)if(sqlite3_column_type(s,i)!=SQLITE_TEXT||!plain(sqlite3_column_text(s,i),sqlite3_column_bytes(s,i),i==2?240:i>=3&&i<=6?120:128))goto done;
        const char *category=(const char*)sqlite3_column_text(s,1);
        if(!strcmp(category,"movie"))out.movies++;
        else if(!strcmp(category,"tv"))out.tv++;
        else if(!strcmp(category,"general")||!strcmp(category,"geography")||!strcmp(category,"history")||!strcmp(category,"science")||!strcmp(category,"sports"))out.other++;
        else goto done;
        if(strcmp((const char*)sqlite3_column_text(s,8),"CC0")||!source_ok((const char*)sqlite3_column_text(s,7)))goto done;
        for(int i=3;i<=6;i++)for(int j=3;j<i;j++)if(!strcasecmp((const char*)sqlite3_column_text(s,i),(const char*)sqlite3_column_text(s,j)))goto done;
    }
    if(rc!=SQLITE_DONE||(!out.movies&&!out.tv&&!out.other))goto done;
    out.bytes=(unsigned)st.st_size;ok=1;
done:sqlite3_finalize(s);sqlite3_close(db);if(ok&&info)*info=out;return ok?0:-1;
}
int qz_pack_validate(const char *path,qz_pack_info *info){return qz_pack_validate_cancel(path,info,NULL,NULL);}
int qz_pack_install(const char *source,const char *dest){
    struct stat st,existing;
    if(!bounded(source,&st))return -1;
    if(!stat(dest,&existing)&&st.st_dev==existing.st_dev&&st.st_ino==existing.st_ino)return -1;
    char tmp[1024];int len=snprintf(tmp,sizeof tmp,"%s.tmp.XXXXXX",dest);
    if(len<0||(size_t)len>=sizeof tmp)return -1;
    int in=open(source,O_RDONLY|O_NOFOLLOW),out=-1,ok=0;
    if(in<0)return -1;
    if(fstat(in,&st)||!S_ISREG(st.st_mode)||st.st_size<=0||st.st_size>MAX_BYTES)goto done;
    out=mkstemp(tmp);if(out<0)goto done;
    char buf[8192];size_t total=0;
    for(;;){
        ssize_t n=read(in,buf,sizeof buf);
        if(n<0&&errno==EINTR)continue;
        if(n<0)goto done;
        if(!n)break;
        total+=(size_t)n;if(total>MAX_BYTES)goto done;
        size_t sent=0;
        while(sent<(size_t)n){ssize_t w=write(out,buf+sent,(size_t)n-sent);if(w<0&&errno==EINTR)continue;if(w<=0)goto done;sent+=(size_t)w;}
    }
    if(total!=(size_t)st.st_size||fsync(out))goto done;
    if(close(out)){out=-1;goto done;}out=-1;
    if(qz_pack_validate(tmp,NULL)||rename(tmp,dest))goto done;
    ok=1;
done:close(in);if(out>=0)close(out);if(!ok&&out!=-1)unlink(tmp);
    /* A closed temporary file still needs cleanup if validation failed. */
    if(!ok&&out==-1)unlink(tmp);
    return ok?0:-1;
}
int qz_pack_remove(const char *path){return unlink(path)&&errno!=ENOENT?-1:0;}

int qz_pack_slot_path(char *out,unsigned size,const char *dir,unsigned slot){
    if(!out||!size||!dir||slot>=QZ_PACK_SLOTS)return -1;
    int n=slot?snprintf(out,size,"%s/community-%u.db",dir,slot):snprintf(out,size,"%s/entertainment.db",dir);
    return n<0||(unsigned)n>=size?-1:0;
}
unsigned qz_pack_slot_load(const char *dir){
    char path[1024];int n=snprintf(path,sizeof path,"%s/active-pack",dir);
    if(n<0||(size_t)n>=sizeof path)return 0;
    int fd=open(path,O_RDONLY|O_NOFOLLOW|O_NONBLOCK);
    if(fd<0)return 0;
    char b[4];ssize_t len=read(fd,b,sizeof b);close(fd);
    return len==2&&b[1]=='\n'&&b[0]>='0'&&b[0]<'0'+QZ_PACK_SLOTS?(unsigned)(b[0]-'0'):0;
}
int qz_pack_slot_save(const char *dir,unsigned slot){
    if(slot>=QZ_PACK_SLOTS)return -1;
    char path[1024],tmp[1024];
    int n=snprintf(path,sizeof path,"%s/active-pack",dir);
    int m=snprintf(tmp,sizeof tmp,"%s/active-pack.tmp.XXXXXX",dir);
    if(n<0||m<0||(size_t)n>=sizeof path||(size_t)m>=sizeof tmp)return -1;
    int fd=mkstemp(tmp);if(fd<0)return -1;
    char b[2]={(char)('0'+slot),'\n'};
    int failed=write(fd,b,sizeof b)!=(ssize_t)sizeof b;
    if(!failed&&fsync(fd))failed=1;
    if(close(fd))failed=1;
    if(!failed&&rename(tmp,path))failed=1;
    if(failed)unlink(tmp);
    return failed?-1:0;
}
