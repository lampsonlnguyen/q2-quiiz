/* Read-only stock library adapter. Schema reference: DiamondBond/q2-mixtape src/lib.c. */
#include "q2quiz/library.h"
#include <sqlite3.h>
#include <stdlib.h>
#include <stdio.h>
#include <string.h>
#include <sys/stat.h>
#include <strings.h>
#define Q2_APP_ID "quiiz"
#include "q2_app_dir.h"   /* .quiiz, or .q2/apps/quiiz on Q2 Pod 2.x */
struct qz_catalog { sqlite3 *db; int album; sqlite3_stmt *candidates[2], *choices[2]; };
static qz_status status(int rc) {
    return rc==SQLITE_BUSY || rc==SQLITE_LOCKED?QZ_BUSY:QZ_IO;
}
qz_status qz_catalog_open(qz_catalog **out,const char *path) {
    if(!out || !path) return QZ_INVALID;
    *out=NULL;
    qz_catalog *c=calloc(1,sizeof *c);
    if(!c) return QZ_IO;
    int rc=sqlite3_open_v2(path,&c->db,SQLITE_OPEN_READONLY,NULL);
    if(rc!=SQLITE_OK) {qz_catalog_close(c);return status(rc);}
    sqlite3_busy_timeout(c->db,250);
    sqlite3_exec(c->db,"PRAGMA cache_size=-1024; PRAGMA temp_store=FILE;",NULL,NULL,NULL);
    sqlite3_stmt *s=NULL;
    rc=sqlite3_prepare_v2(c->db,"SELECT name,songer FROM songtable LIMIT 0",-1,&s,NULL);
    sqlite3_finalize(s);
    if(rc!=SQLITE_OK) {qz_catalog_close(c);return status(rc);}
    s=NULL;
    c->album=sqlite3_prepare_v2(c->db,"SELECT album FROM songtable LIMIT 0",-1,&s,NULL)==SQLITE_OK;
    sqlite3_finalize(s);
    *out=c;return QZ_OK;
}
void qz_catalog_close(qz_catalog *c) {if(c){for(unsigned i=0;i<2;i++){sqlite3_finalize(c->candidates[i]);sqlite3_finalize(c->choices[i]);}sqlite3_close(c->db);free(c);}}
static uint64_t hash(const char *s) {
    uint64_t h=UINT64_C(14695981039346656037);
    for(;*s;s++)h=(h^(unsigned char)*s)*UINT64_C(1099511628211);
    return h;
}
static int copy(char *out,const unsigned char *s) {
    if(!s || strlen((const char *)s)>=QZ_TEXT || !*s) return 0;
    strcpy(out,(const char *)s);return 1;
}

/* Firmware duration cache: sorted little-endian records, read only, bounded memory. */
static uint64_t le(const unsigned char *b,unsigned n){
    uint64_t v=0;for(unsigned i=0;i<n;i++)v|=(uint64_t)b[i]<<(8*i);return v;
}
static unsigned duration(const char *path){
    FILE *f=fopen("/mnt/data/ringnav-durations-v1","rb");if(!f)return 0;
    unsigned char h[8],b[24];unsigned result=0;
    if(fread(h,1,8,f)!=8||memcmp(h,"Q2DUR2",7)||fseek(f,0,SEEK_END))goto done;
    long len=ftell(f);if(len<8||(len-8)%24)goto done;
    long lo=0,hi=(len-8)/24;uint64_t key=hash(path);
    while(lo<hi){
        long m=lo+(hi-lo)/2;
        if(fseek(f,8+m*24,SEEK_SET)||fread(b,1,24,f)!=24)break;
        uint64_t k=le(b,8);
        if(k<key)lo=m+1;else if(k>key)hi=m;else{
            struct stat st;uint64_t sec=le(b+20,4);
            if(!stat(path,&st)&&(uint32_t)st.st_size==le(b+8,4)&&(uint32_t)st.st_mtime==le(b+12,4)&&sec>0&&sec<=86400)result=(unsigned)sec;
            break;
        }
    }
done: fclose(f);return result;
}
/* Only local regular files. Reject cue slices when the firmware exposes them. */
static qz_status audio_question(qz_catalog *c,qz_rng *r,qz_kind kind,const uint64_t *exclude,size_t count,qz_question *out){
    sqlite3_stmt *s=NULL;
    const char *field=kind==QZ_AUDIO_ARTIST?"songer":(kind==QZ_AUDIO_ALBUM||kind==QZ_COVER)?"album":"name";
    char sql[512];
    snprintf(sql,sizeof sql,"SELECT %s,fileurl FROM songtable WHERE trim(%s)<>'' AND ifnull(time,0)<=0 AND ifnull(time_end,0)<=0 ORDER BY %s COLLATE NOCASE,fileurl",field,field,field);
    int rc=sqlite3_prepare_v2(c->db,sql,-1,&s,NULL);
    if(rc!=SQLITE_OK){sqlite3_finalize(s);return QZ_UNAVAILABLE;}
    qz_question q={.kind=kind};
    char answer[QZ_TEXT]="";
    uint32_t seen=0;
    /* Uniform reservoir of up to 32 paths; defer SD metadata reads until selection. */
    struct audio_pick {char answer[QZ_TEXT],path[1024];uint64_t id;} *picks=calloc(32,sizeof *picks);
    if(!picks){sqlite3_finalize(s);return QZ_IO;}
    while((rc=sqlite3_step(s))==SQLITE_ROW){
        char t[QZ_TEXT]; const char *p=(const char *)sqlite3_column_text(s,1);
        if(!copy(t,sqlite3_column_text(s,0))||!p||strncmp(p,"/mnt/mmc/",9)||strlen(p)>=sizeof q.audio_path)continue;
        if(!strncmp(p,"/mnt/mmc/audiobooks/",19)||!strncmp(p,"/mnt/mmc/podcasts/",18))continue;
        const char *ext=strrchr(p,'.');if(ext&&!strcasecmp(ext,".m4b"))continue;
        uint64_t id=hash(p)^((uint64_t)kind<<60);
        size_t i=0;while(i<count&&exclude[i]!=id)i++;if(i<count)continue;
        uint32_t slot=seen<32?seen:qz_random(r,seen+1);seen++;
        if(slot<32){strcpy(picks[slot].answer,t);strcpy(picks[slot].path,p);picks[slot].id=id;}
    }
    sqlite3_finalize(s);s=NULL;
    if(rc!=SQLITE_DONE){free(picks);return status(rc);}
    unsigned remaining=seen<32?seen:32;
    int found=0;
    while(remaining){
        unsigned slot=qz_random(r,remaining);
        struct audio_pick pick=picks[slot];picks[slot]=picks[--remaining];
        const char *p=pick.path;struct stat st;
        if(stat(p,&st)||!S_ISREG(st.st_mode))continue;
        char cover[1024]="";uint64_t id=pick.id;
        if(kind==QZ_COVER){
            const char *slash=strrchr(p,'/');
            static const char *names[]={"cover.jpg","folder.jpg","front.jpg","cover.png","folder.png","front.png","Cover.jpg","Folder.jpg","Front.jpg"};
            if(!slash)continue;
            for(unsigned j=0;j<sizeof names/sizeof names[0];j++){
                int n=snprintf(cover,sizeof cover,"%.*s/%s",(int)(slash-p),p,names[j]);
                if(n>0&&n<(int)sizeof cover&&!stat(cover,&st)&&S_ISREG(st.st_mode))break;
                cover[0]=0;
            }
            if(!cover[0])strcpy(cover,p);
            id=hash(cover)^((uint64_t)kind<<60);
            size_t j=0;while(j<count&&exclude[j]!=id)j++;if(j<count)continue;
        }
        strcpy(answer,pick.answer);strcpy(q.audio_path,p);strcpy(q.cover_path,cover);
        q.cover_embedded=kind==QZ_COVER&&!strcmp(cover,p);q.id=id;found=1;break;
    }
    free(picks);
    if(!found)return QZ_EMPTY;
    snprintf(sql,sizeof sql,"SELECT min(%s) FROM songtable WHERE trim(%s)<>'' AND %s<>? COLLATE NOCASE GROUP BY %s COLLATE NOCASE ORDER BY %s COLLATE NOCASE",field,field,field,field,field);
    rc=sqlite3_prepare_v2(c->db,sql,-1,&s,NULL);
    if(rc!=SQLITE_OK){sqlite3_finalize(s);return status(rc);}
    if(sqlite3_bind_text(s,1,answer,-1,SQLITE_TRANSIENT)!=SQLITE_OK){sqlite3_finalize(s);return QZ_IO;}
    strcpy(q.choices[0],answer);seen=0;
    while((rc=sqlite3_step(s))==SQLITE_ROW){
        char t[QZ_TEXT];if(!copy(t,sqlite3_column_text(s,0)))continue;
        uint32_t j=seen<3?seen:qz_random(r,seen+1);seen++;
        if(j<3)strcpy(q.choices[j+1],t);
    }
    sqlite3_finalize(s);
    if(rc!=SQLITE_DONE)return status(rc);
    if(seen<3)return QZ_EMPTY;
    for(unsigned i=3;i>0;i--){unsigned j=qz_random(r,i+1);char tmp[QZ_TEXT];strcpy(tmp,q.choices[i]);strcpy(q.choices[i],q.choices[j]);strcpy(q.choices[j],tmp);}
    for(unsigned i=0;i<4;i++)if(!strcmp(q.choices[i],answer))q.correct=i;
    if(kind==QZ_COVER){q.audio_path[0]=0;strcpy(q.prompt,"Name this album");*out=q;return QZ_OK;}
    unsigned sec=duration(q.audio_path);
    q.audio_offset=sec>10?qz_random(r,sec-10+1):0;
    strcpy(q.prompt,kind==QZ_AUDIO_ARTIST?"Who is performing?":kind==QZ_AUDIO_ALBUM?"Which album is this from?":"Which song is playing?");
    *out=q;return QZ_OK;
}

/* Flash-resident C bank. The same data works on a brand-new Q2, with no
 * database.db, no SD music and no downloaded question packs. */
static const struct {
    uint64_t id;
    const char *prompt;
    const char *choices[4]; /* correct answer first */
} builtin_music[]={
#include "music_bank.inc"
#include "music_extra.inc"
};
qz_status qz_builtin_music_question(qz_rng *r,const uint64_t *exclude,size_t count,qz_question *out){
    if(!r||!out||(count&&!exclude))return QZ_INVALID;
    size_t pick=0;unsigned seen=0;
    for(size_t i=0;i<sizeof builtin_music/sizeof builtin_music[0];i++){
        size_t j=0;while(j<count&&exclude[j]!=builtin_music[i].id)j++;
        if(j<count)continue;
        if(qz_random(r,++seen)==0)pick=i;
    }
    if(!seen)return QZ_EMPTY;
    qz_question q={.id=builtin_music[pick].id,.kind=QZ_FACT};
    strcpy(q.prompt,builtin_music[pick].prompt);
    for(unsigned i=0;i<4;i++)strcpy(q.choices[i],builtin_music[pick].choices[i]);
    for(unsigned i=3;i>0;i--){
        unsigned j=qz_random(r,i+1);char tmp[QZ_TEXT];
        strcpy(tmp,q.choices[i]);strcpy(q.choices[i],q.choices[j]);strcpy(q.choices[j],tmp);
        if(q.correct==i)q.correct=j;else if(q.correct==j)q.correct=i;
    }
    *out=q;return QZ_OK;
}

/* Separate read-only cache. No network access from gameplay. */
qz_status qz_synced_music_question(qz_rng *r,const uint64_t *exclude,size_t count,qz_question *out){
    if(!r||!out||(count&&!exclude))return QZ_INVALID;
    sqlite3 *db=NULL;sqlite3_stmt *s=NULL; qz_status result=QZ_IO;
    const char *path=getenv("QUIIZ_FACTS");
    if(!path||!*path)path=q2_app_path("musicbrainz.db");
    if(sqlite3_open_v2(path,&db,SQLITE_OPEN_READONLY,NULL)!=SQLITE_OK){result=QZ_UNAVAILABLE;goto done;}
    sqlite3_busy_timeout(db,250);
    const char *sql="SELECT min(artist),min(value),predicate FROM facts WHERE predicate IN ('begin_area','formation_year','birth_year') AND license='CC0' GROUP BY artist COLLATE NOCASE,predicate HAVING count(DISTINCT value COLLATE NOCASE)=1 AND predicate IN (SELECT predicate FROM facts WHERE license='CC0' AND length(value) BETWEEN 1 AND 511 GROUP BY predicate HAVING count(DISTINCT value COLLATE NOCASE)>=4) ORDER BY artist COLLATE NOCASE,predicate";
    if(sqlite3_prepare_v2(db,sql,-1,&s,NULL)!=SQLITE_OK)goto done;
    qz_question q={.kind=QZ_FACT};char artist[QZ_TEXT],answer[QZ_TEXT],predicate[32]="";unsigned seen=0;int rc;
    while((rc=sqlite3_step(s))==SQLITE_ROW){
        char a[QZ_TEXT],v[QZ_TEXT];
        if(!copy(a,sqlite3_column_text(s,0))||!copy(v,sqlite3_column_text(s,1))||strlen(a)>150)continue;
        const char *pred=(const char *)sqlite3_column_text(s,2);if(!pred||strlen(pred)>=sizeof predicate)continue;
        uint64_t id=hash(a)^hash(pred)^((uint64_t)QZ_FACT<<60);
        size_t i=0;while(i<count&&exclude[i]!=id)i++;if(i<count)continue;
        if(qz_random(r,++seen)==0){strcpy(artist,a);strcpy(answer,v);strcpy(predicate,pred);q.id=id;}
    }
    sqlite3_finalize(s);s=NULL;
    if(rc!=SQLITE_DONE)goto done;
    if(!seen){result=QZ_EMPTY;goto done;}
    if(sqlite3_prepare_v2(db,"SELECT min(value) FROM facts WHERE predicate=? AND license='CC0' AND value<>? COLLATE NOCASE GROUP BY value COLLATE NOCASE ORDER BY value COLLATE NOCASE",-1,&s,NULL)!=SQLITE_OK)goto done;
    if(sqlite3_bind_text(s,1,predicate,-1,SQLITE_TRANSIENT)!=SQLITE_OK||sqlite3_bind_text(s,2,answer,-1,SQLITE_TRANSIENT)!=SQLITE_OK)goto done;
    strcpy(q.choices[0],answer);seen=0;
    while((rc=sqlite3_step(s))==SQLITE_ROW){
        char v[QZ_TEXT];if(!copy(v,sqlite3_column_text(s,0)))continue;
        unsigned j=seen<3?seen:qz_random(r,seen+1);seen++;
        if(j<3)strcpy(q.choices[j+1],v);
    }
    if(rc!=SQLITE_DONE)goto done;
    if(seen<3){result=QZ_EMPTY;goto done;}
    for(unsigned i=3;i>0;i--){unsigned j=qz_random(r,i+1);char tmp[QZ_TEXT];strcpy(tmp,q.choices[i]);strcpy(q.choices[i],q.choices[j]);strcpy(q.choices[j],tmp);}
    for(unsigned i=0;i<4;i++)if(!strcmp(q.choices[i],answer))q.correct=i;
    if(!strcmp(predicate,"formation_year"))snprintf(q.prompt,sizeof q.prompt,"When was %.150s formed?",artist);
    else if(!strcmp(predicate,"birth_year"))snprintf(q.prompt,sizeof q.prompt,"When was %.150s born?",artist);
    else snprintf(q.prompt,sizeof q.prompt,"Where did %.150s begin?",artist);
    *out=q;result=QZ_OK;
done: sqlite3_finalize(s);sqlite3_close(db);return result;
}

/* Immutable local entertainment pack. Never contact a network service. */
static qz_status pack_question(qz_rng *r,qz_kind kind,const uint64_t *exclude,size_t count,qz_question *out){
    sqlite3 *db=NULL;sqlite3_stmt *s=NULL;qz_status result=QZ_IO;
    const char *path=getenv("QUIIZ_PACK");
    if(!path||!*path)path=q2_app_path("entertainment.db");
    struct stat st;
    if(stat(path,&st)||!S_ISREG(st.st_mode)||st.st_size>32*1024*1024)return QZ_UNAVAILABLE;
    if(sqlite3_open_v2(path,&db,SQLITE_OPEN_READONLY,NULL)!=SQLITE_OK){result=QZ_UNAVAILABLE;goto done;}
    sqlite3_busy_timeout(db,250);
    sqlite3_exec(db,"PRAGMA cache_size=-512; PRAGMA temp_store=FILE;",NULL,NULL,NULL);
    if(sqlite3_prepare_v2(db,"PRAGMA user_version",-1,&s,NULL)!=SQLITE_OK||sqlite3_step(s)!=SQLITE_ROW||sqlite3_column_int(s,0)!=1){result=QZ_INVALID;goto done;}
    sqlite3_finalize(s);s=NULL;
    if(sqlite3_prepare_v2(db,"SELECT id,prompt,answer,wrong1,wrong2,wrong3 FROM questions WHERE category IN ('movie','tv','general','geography','history','science','sports') AND (category=? OR (?='entertainment' AND category IN ('movie','tv')) OR ?='all') ORDER BY id",-1,&s,NULL)!=SQLITE_OK)goto done;
    const char *category=kind==QZ_MOVIE?"movie":kind==QZ_TV?"tv":kind==QZ_ENTERTAINMENT?"entertainment":kind==QZ_GENERAL?"general":kind==QZ_GEOGRAPHY?"geography":kind==QZ_HISTORY?"history":kind==QZ_SCIENCE?"science":kind==QZ_SPORTS?"sports":"all";
    if(sqlite3_bind_text(s,1,category,-1,SQLITE_STATIC)!=SQLITE_OK||sqlite3_bind_text(s,2,category,-1,SQLITE_STATIC)!=SQLITE_OK||sqlite3_bind_text(s,3,category,-1,SQLITE_STATIC)!=SQLITE_OK)goto done;
    unsigned seen=0;int rc;qz_question q={.kind=kind};
    while((rc=sqlite3_step(s))==SQLITE_ROW){
        sqlite3_int64 raw=sqlite3_column_int64(s,0);
        if(raw<=0||raw>INT64_C(0x0fffffffffffffff))continue;
        uint64_t id=(uint64_t)raw|UINT64_C(0xe000000000000000);
        size_t i=0;while(i<count&&exclude[i]!=id)i++;if(i<count)continue;
        qz_question candidate={.id=id,.kind=kind};
        if(!copy(candidate.prompt,sqlite3_column_text(s,1)))continue;
        int valid=1;
        for(unsigned a=0;a<4;a++){
            if(!copy(candidate.choices[a],sqlite3_column_text(s,2+(int)a))){valid=0;break;}
            for(unsigned b=0;b<a;b++)if(!strcasecmp(candidate.choices[a],candidate.choices[b]))valid=0;
        }
        if(valid&&qz_random(r,++seen)==0)q=candidate;
    }
    if(rc!=SQLITE_DONE)goto done;
    if(!seen){result=QZ_EMPTY;goto done;}
    for(unsigned i=3;i>0;i--){
        unsigned j=qz_random(r,i+1);char tmp[QZ_TEXT];strcpy(tmp,q.choices[i]);strcpy(q.choices[i],q.choices[j]);strcpy(q.choices[j],tmp);
        if(q.correct==i)q.correct=j;else if(q.correct==j)q.correct=i;
    }
    *out=q;result=QZ_OK;
done:sqlite3_finalize(s);sqlite3_close(db);return result;
}

qz_status qz_catalog_question(qz_catalog *c,qz_rng *r,qz_kind kind,const uint64_t *exclude,size_t count,qz_question *out) {
    if(!r||!out||(count&&!exclude))return QZ_INVALID;
    if(kind>=QZ_MOVIE&&kind<QZ_KIND_COUNT)return pack_question(r,kind,exclude,count,out);
    if(kind==QZ_FACT){
        /* Mix public facts with synced library-artist facts. A missing,
         * unreadable or exhausted cache must never block the built-in bank. */
        int builtin_first=qz_random(r,2)==0;
        qz_status rc=builtin_first?qz_builtin_music_question(r,exclude,count,out):qz_synced_music_question(r,exclude,count,out);
        if(rc==QZ_OK)return rc;
        return builtin_first?qz_synced_music_question(r,exclude,count,out):qz_builtin_music_question(r,exclude,count,out);
    }
    if(!c)return QZ_UNAVAILABLE;
    if(kind==QZ_TITLE||kind==QZ_AUDIO_ARTIST||kind==QZ_AUDIO_ALBUM||kind==QZ_COVER)return audio_question(c,r,kind,exclude,count,out);
    if(kind!=QZ_ARTIST && kind!=QZ_ALBUM)return QZ_UNAVAILABLE;
    if(kind==QZ_ALBUM&&!c->album)return QZ_UNAVAILABLE;
    const char *field=kind==QZ_ARTIST?"songer":"album";
    char sql[1024], title[QZ_TEXT], answer[QZ_TEXT];
    sqlite3_stmt *s=NULL;
    qz_question q={.kind=kind};
    /* Reservoir sampling: one candidate in memory, deterministic order, no ORDER BY random(). */
    snprintf(sql,sizeof sql,"SELECT name,min(%s) FROM songtable WHERE trim(name)<>'' AND trim(%s)<>'' GROUP BY name COLLATE NOCASE HAVING count(DISTINCT %s COLLATE NOCASE)=1 ORDER BY name COLLATE NOCASE",field,field,field);
    unsigned slot=kind==QZ_ARTIST?0:1;
    int rc=SQLITE_OK;
    if(!c->candidates[slot])rc=sqlite3_prepare_v2(c->db,sql,-1,&c->candidates[slot],NULL);
    if(rc!=SQLITE_OK)return status(rc);
    s=c->candidates[slot];
    uint32_t seen=0;
    while((rc=sqlite3_step(s))==SQLITE_ROW) {
        char t[QZ_TEXT], a[QZ_TEXT];
        if(!copy(t,sqlite3_column_text(s,0))||!copy(a,sqlite3_column_text(s,1)))continue;
        uint64_t id=hash(t)^((uint64_t)kind<<60);
        size_t i=0;while(i<count&&exclude[i]!=id)i++;
        if(i<count)continue;
        if(qz_random(r,++seen)==0){strcpy(title,t);strcpy(answer,a);q.id=id;}
    }
    sqlite3_reset(s);s=NULL;
    if(rc!=SQLITE_DONE)return status(rc);
    if(!seen)return QZ_EMPTY;
    int n=snprintf(q.prompt,sizeof q.prompt,kind==QZ_ARTIST?"Who performs %s in your library?":"Which album contains %s in your library?",title);
    if(n<0||n>=(int)sizeof q.prompt)return QZ_EMPTY;
    strcpy(q.choices[0],answer);
    snprintf(sql,sizeof sql,"SELECT min(%s) FROM songtable WHERE trim(%s)<>'' AND %s<>? COLLATE NOCASE GROUP BY %s COLLATE NOCASE ORDER BY %s COLLATE NOCASE",field,field,field,field,field);
    if(!c->choices[slot])rc=sqlite3_prepare_v2(c->db,sql,-1,&c->choices[slot],NULL);else rc=SQLITE_OK;
    if(rc!=SQLITE_OK)return status(rc);
    s=c->choices[slot];
    if(sqlite3_bind_text(s,1,answer,-1,SQLITE_TRANSIENT)!=SQLITE_OK){sqlite3_reset(s);sqlite3_clear_bindings(s);return QZ_IO;}
    seen=0;
    while((rc=sqlite3_step(s))==SQLITE_ROW){
        char a[QZ_TEXT];if(!copy(a,sqlite3_column_text(s,0)))continue;
        uint32_t j=seen<3?seen:qz_random(r,seen+1);seen++;
        if(j<3)strcpy(q.choices[j+1],a);
    }
    sqlite3_reset(s);sqlite3_clear_bindings(s);
    if(rc!=SQLITE_DONE)return status(rc);
    if(seen<3)return QZ_EMPTY;
    for(unsigned i=3;i>0;i--){
        unsigned j=qz_random(r,i+1);char tmp[QZ_TEXT];
        strcpy(tmp,q.choices[i]);strcpy(q.choices[i],q.choices[j]);strcpy(q.choices[j],tmp);
    }
    for(unsigned i=0;i<4;i++)if(!strcmp(q.choices[i],answer))q.correct=i;
    *out=q;return QZ_OK;
}
