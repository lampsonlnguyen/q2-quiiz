/* Firmware libcurl ABI and CA bundle, as used by q2-mixtape src/net.c.
 * Keep certificate time validation enabled; a wrong device clock must be corrected. */
#include "q2quiz/net.h"
#include <stdlib.h>
#include <stdio.h>
#include <string.h>
void *curl_easy_init(void);
int curl_easy_setopt(void *,int,...);
int curl_easy_perform(void *);
int curl_easy_getinfo(void *,int,...);
void curl_easy_cleanup(void *);
char *curl_easy_escape(void *,const char *,int);
void curl_free(void *);
#define MAX_BODY (512u*1024u)
typedef struct {char *p;size_t n;int (*cancel)(void *);void *ctx;} response;
static size_t receive(char *p,size_t size,size_t n,void *opaque){
    response *r=opaque;
    if(size&&n>(MAX_BODY-r->n)/size)return 0;
    size_t bytes=size*n;
    char *next=realloc(r->p,r->n+bytes+1);
    if(!next)return 0;
    r->p=next;memcpy(r->p+r->n,p,bytes);r->n+=bytes;r->p[r->n]=0;
    return bytes;
}
static int progress(void *opaque,double a,double b,double c,double d){
    response *r=opaque;(void)a;(void)b;(void)c;(void)d;
    return r->cancel&&r->cancel(r->ctx);
}
static int fetch(const char *prefix,const char *query,char **body,int (*cancel)(void *),void *ctx){
    if(!body)return -1;
    *body=NULL;
    void *h=curl_easy_init();if(!h)return -1;
    response r={.cancel=cancel,.ctx=ctx};int result=-1;long status=0;
    char *q=curl_easy_escape(h,query,0);
    if(!q)goto done;
    char url[4096];int len=snprintf(url,sizeof url,"%s%s",prefix,q);
    curl_free(q);
    if(len<0||len>=(int)sizeof url)goto done;
    if(curl_easy_setopt(h,10002,url)||curl_easy_setopt(h,10065,"/etc/scrobble-ca.pem")||
       curl_easy_setopt(h,64,1L)||curl_easy_setopt(h,81,2L)||
       curl_easy_setopt(h,99,1L)||curl_easy_setopt(h,78,15L)||curl_easy_setopt(h,13,30L)||
       curl_easy_setopt(h,10018,"QUIIZ/0.1 (https://github.com/lampsonlnguyen/q2-quiiz)")||
       curl_easy_setopt(h,20011,receive)||curl_easy_setopt(h,10001,&r)||
       curl_easy_setopt(h,43,0L)||curl_easy_setopt(h,20056,progress)||curl_easy_setopt(h,10057,&r))goto done;
    if(curl_easy_perform(h)||curl_easy_getinfo(h,0x200002,&status))goto done;
    if(status!=200){result=(int)status;goto done;}
    if(!r.p)goto done;
    *body=r.p;r.p=NULL;result=0;
done:free(r.p);curl_easy_cleanup(h);return result;
}

int qz_mb_fetch(const char *artist,char **body,int (*cancel)(void *),void *ctx){
    if(!artist||!*artist||strlen(artist)>160)return -1;
    char phrase[336]="artist:\"";size_t n=strlen(phrase);
    for(const char *p=artist;*p;p++){
        if(*p=='"'||*p=='\\')phrase[n++]='\\';
        phrase[n++]=*p;
    }
    phrase[n++]='"';phrase[n]=0;
    return fetch("https://musicbrainz.org/ws/2/artist/?fmt=json&limit=25&query=",phrase,body,cancel,ctx);
}
int qz_wd_fetch(const char *id,char **body,int (*cancel)(void *),void *ctx){
    if(!id||strlen(id)!=36)return -1;
    for(int i=0;i<36;i++)if(i==8||i==13||i==18||i==23){if(id[i]!='-')return -1;}else if(!strchr("0123456789abcdefABCDEF",id[i]))return -1;
    char q[1024];
    int len=snprintf(q,sizeof q,
      "SELECT DISTINCT ?item ?kind ?year WHERE { ?item wdt:P434 \"%s\". "
      "{ ?item wdt:P31 wd:Q5; p:P569/psv:P569 ?date. BIND(\"birth_year\" AS ?kind) } UNION "
      "{ ?item wdt:P31/wdt:P279* wd:Q215380; p:P571/psv:P571 ?date. BIND(\"formation_year\" AS ?kind) } "
      "?date wikibase:timePrecision ?precision; wikibase:timeValue ?time. FILTER(?precision >= 9) BIND(YEAR(?time) AS ?year) } LIMIT 30",id);
    if(len<0||len>=(int)sizeof q)return -1;
    return fetch("https://query.wikidata.org/sparql?format=json&query=",q,body,cancel,ctx);
}

/* Fixed first-party HTTPS endpoint. No redirects, no user metadata. */
#include <unistd.h>
#include <errno.h>
#define PACK_LIMIT (32u*1024u*1024u)
typedef struct {int fd;unsigned bytes;int (*cancel)(void *);void (*update)(void *,unsigned);void *ctx;} pack_response;
static size_t pack_receive(char *p,size_t size,size_t n,void *opaque){
    pack_response *r=opaque;
    if((r->cancel&&r->cancel(r->ctx))||(size&&n>(PACK_LIMIT-r->bytes)/size))return 0;
    size_t bytes=size*n,done=0;
    while(done<bytes){
        ssize_t k=write(r->fd,p+done,bytes-done);
        if(k<0&&errno==EINTR)continue;
        if(k<=0)return 0;
        done+=(size_t)k;
    }
    r->bytes+=(unsigned)bytes;
    if(r->update)r->update(r->ctx,r->bytes);
    return bytes;
}
static int pack_progress(void *opaque,double total,double received,double a,double b){
    pack_response *r=opaque;(void)received;(void)a;(void)b;
    return total>PACK_LIMIT||(r->cancel&&r->cancel(r->ctx));
}
int qz_pack_download(int fd,int (*cancel)(void *),void (*update)(void *,unsigned),void *ctx){
    void *h=curl_easy_init();if(!h)return -1;
    pack_response r={.fd=fd,.cancel=cancel,.update=update,.ctx=ctx};int result=-1;long status=0;
    if(curl_easy_setopt(h,10002,"https://raw.githubusercontent.com/lampsonlnguyen/q2-quiiz/main/packs/entertainment.db")||
       curl_easy_setopt(h,10065,"/etc/scrobble-ca.pem")||curl_easy_setopt(h,64,1L)||curl_easy_setopt(h,81,2L)||
       curl_easy_setopt(h,99,1L)||curl_easy_setopt(h,78,15L)||curl_easy_setopt(h,13,120L)||
       curl_easy_setopt(h,52,0L)||curl_easy_setopt(h,10018,"QUIIZ/0.1")||
       curl_easy_setopt(h,20011,pack_receive)||curl_easy_setopt(h,10001,&r)||
       curl_easy_setopt(h,43,0L)||curl_easy_setopt(h,20056,pack_progress)||curl_easy_setopt(h,10057,&r))goto done;
    if(curl_easy_perform(h)||curl_easy_getinfo(h,0x200002,&status))goto done;
    result=status==200&&r.bytes?0:status==404?404:-1;
done:curl_easy_cleanup(h);return result;
}

#include "q2quiz/digest.h"
typedef struct {char text[65];unsigned used;} checksum_response;
static size_t checksum_receive(char *p,size_t size,size_t n,void *opaque){
    checksum_response *r=opaque;
    if(size&&n>(sizeof r->text-r->used)/size)return 0;
    size_t bytes=size*n;memcpy(r->text+r->used,p,bytes);r->used+=(unsigned)bytes;return bytes;
}
int qz_pack_checksum(char hex[65],int (*cancel)(void *),void *ctx){
    void *h=curl_easy_init();if(!h)return -1;
    checksum_response r={0};response progress_ctx={.cancel=cancel,.ctx=ctx};int result=-1;long status=0;
    if(curl_easy_setopt(h,10002,"https://raw.githubusercontent.com/lampsonlnguyen/q2-quiiz/main/packs/entertainment.sha256")||
       curl_easy_setopt(h,10065,"/etc/scrobble-ca.pem")||curl_easy_setopt(h,64,1L)||curl_easy_setopt(h,81,2L)||
       curl_easy_setopt(h,99,1L)||curl_easy_setopt(h,78,15L)||curl_easy_setopt(h,13,30L)||curl_easy_setopt(h,52,0L)||
       curl_easy_setopt(h,10018,"QUIIZ/0.1")||curl_easy_setopt(h,20011,checksum_receive)||curl_easy_setopt(h,10001,&r)||
       curl_easy_setopt(h,43,0L)||curl_easy_setopt(h,20056,progress)||curl_easy_setopt(h,10057,&progress_ctx))goto done;
    if(curl_easy_perform(h)||curl_easy_getinfo(h,0x200002,&status))goto done;
    if(status==404)result=404;
    else if(status==200)result=qz_digest_parse(r.text,r.used,hex);
done:curl_easy_cleanup(h);return result;
}
