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
int qz_mb_fetch(const char *artist,char **body,int (*cancel)(void *),void *ctx){
    if(!body)return -1;
    *body=NULL;
    if(!artist||!*artist||strlen(artist)>160)return -1;
    char phrase[336]="artist:\"";size_t n=strlen(phrase);
    for(const char *p=artist;*p;p++){
        if(*p=='"'||*p=='\\')phrase[n++]='\\';
        phrase[n++]=*p;
    }
    phrase[n++]='"';phrase[n]=0;
    void *h=curl_easy_init();if(!h)return -1;
    response r={.cancel=cancel,.ctx=ctx};int result=-1;long status=0;
    char *q=curl_easy_escape(h,phrase,0);
    if(!q)goto done;
    char url[1200];int len=snprintf(url,sizeof url,"https://musicbrainz.org/ws/2/artist/?fmt=json&limit=25&query=%s",q);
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
