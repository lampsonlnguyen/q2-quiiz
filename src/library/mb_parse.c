/* Bounded recursive JSON reader. Unknown fields are validated and skipped. */
#include "q2quiz/sync.h"
#include <ctype.h>
#include <string.h>
#include <strings.h>
#include <stdlib.h>
typedef struct {const char *p;unsigned depth;} parser;
static void ws(parser *s){while(*s->p&&strchr(" \t\r\n",*s->p))s->p++;}
static int take(parser *s,char c){ws(s);if(*s->p!=c)return 0;s->p++;return 1;}
static int hex(parser *s){int n=0;for(int i=0;i<4;i++){unsigned char c=*s->p;if(!c||!isxdigit(c))return -1;s->p++;n=n*16+(c<='9'?c-'0':(c|32)-'a'+10);}return n;}
static int str(parser *s,char *out,size_t cap){
    if(!take(s,'"'))return 0;
    size_t n=0;
    while(*s->p&&*s->p!='"'){
        unsigned c=(unsigned char)*s->p++;
        if(c<32)return 0;
        unsigned char b[4];size_t k=1;
        if(c=='\\'){
            c=(unsigned char)*s->p;if(!c)return 0;s->p++;
            if(c=='u'){
                int u=hex(s);if(u<0)return 0;
                if(u>=0xd800&&u<=0xdbff){
                    if(!take(s,'\\')||*s->p!='u')return 0;
                    s->p++;int v=hex(s);if(v<0xdc00||v>0xdfff)return 0;
                    u=0x10000+(u-0xd800)*1024+v-0xdc00;
                }else if(u>=0xdc00&&u<=0xdfff)return 0;
                if(!u)return 0;
                if(u<128)b[0]=(unsigned char)u;
                else if(u<2048){k=2;b[0]=0xc0|(u>>6);b[1]=0x80|(u&63);}
                else if(u<65536){k=3;b[0]=0xe0|(u>>12);b[1]=0x80|((u>>6)&63);b[2]=0x80|(u&63);}
                else{k=4;b[0]=0xf0|(u>>18);b[1]=0x80|((u>>12)&63);b[2]=0x80|((u>>6)&63);b[3]=0x80|(u&63);}
            }else{
                const char *esc="\"\\/bfnrt",*v=strchr(esc,(int)c);
                if(!v)return 0;
                b[0]=(unsigned char)"\"\\/\b\f\n\r\t"[v-esc];
            }
        }else b[0]=(unsigned char)c;
        if(out&&n+k<cap)memcpy(out+n,b,k);
        n+=k;
    }
    if(*s->p!='"')return 0;
    s->p++;
    if(out){if(n>=cap)out[0]=0;else out[n]=0;}
    return 1;
}
static int number(parser *s){
    ws(s);const char *p=s->p;
    if(*p=='-')p++;
    if(*p=='0')p++;else{if(*p<'1'||*p>'9')return 0;while(isdigit((unsigned char)*p))p++;}
    if(*p=='.'){p++;if(!isdigit((unsigned char)*p))return 0;while(isdigit((unsigned char)*p))p++;}
    if(*p=='e'||*p=='E'){p++;if(*p=='+'||*p=='-')p++;if(!isdigit((unsigned char)*p))return 0;while(isdigit((unsigned char)*p))p++;}
    s->p=p;return 1;
}
static int skip(parser *s){
    ws(s);if(++s->depth>32)return 0;
    int ok=0;
    if(*s->p=='"')ok=str(s,NULL,0);
    else if(*s->p=='{'||*s->p=='['){
        int obj=*s->p++=='{';char end=obj?'}':']';
        if(take(s,end))ok=1;
        else do{if(obj&&(!str(s,NULL,0)||!take(s,':')))break;if(!skip(s))break;if(take(s,end)){ok=1;break;}}while(take(s,','));
    }else if(!strncmp(s->p,"null",4)||!strncmp(s->p,"true",4)){s->p+=4;ok=1;}
    else if(!strncmp(s->p,"false",5)){s->p+=5;ok=1;}
    else ok=number(s);
    s->depth--;return ok;
}
static int integer(parser *s,int *v){
    ws(s);const char *p=s->p;if(!isdigit((unsigned char)*p))return 0;
    unsigned x=0;while(isdigit((unsigned char)*p)){if(x>1000000)return 0;x=x*10+(unsigned)(*p++-'0');}
    *v=(int)x;s->p=p;return 1;
}
static int area(parser *s,char *out){
    if(!take(s,'{'))return skip(s);
    if(take(s,'}'))return 1;
    do{char k[64];if(!str(s,k,sizeof k)||!take(s,':'))return 0;
        if(!strcmp(k,"name")){if(!str(s,out,512))return 0;}
        else if(!skip(s))return 0;
        if(take(s,'}'))return 1;
    }while(take(s,','));return 0;
}
static int uuid_ok(const char *id){
    if(strlen(id)!=36)return 0;
    for(int i=0;i<36;i++){if(i==8||i==13||i==18||i==23){if(id[i]!='-')return 0;}else if(!isxdigit((unsigned char)id[i]))return 0;}
    return 1;
}
static int artist_obj(parser *s,const char *want,int *matches,qz_mb_fact *out){
    char name[512]="",id[37]="",place[512]="";int score=-1;
    if(!take(s,'{'))return 0;
    if(!take(s,'}'))do{
        char k[64];if(!str(s,k,sizeof k)||!take(s,':'))return 0;
        if(!strcmp(k,"name")){if(!str(s,name,sizeof name))return 0;}
        else if(!strcmp(k,"id")){if(!str(s,id,sizeof id))return 0;}
        else if(!strcmp(k,"score")){if(!integer(s,&score))return 0;}
        else if(!strcmp(k,"begin-area")){if(!area(s,place))return 0;}
        else if(!skip(s))return 0;
        if(take(s,'}'))goto done;
    }while(take(s,','));
    else goto done;
    return 0;
done:
    if(!strcasecmp(name,want)){(*matches)++;if(score==100&&uuid_ok(id)&&place[0]){strcpy(out->id,id);strcpy(out->area,place);}}
    return 1;
}
int qz_mb_parse(const char *json,const char *artist,qz_mb_fact *out){
    if(!json||!artist||!*artist||!out)return -1;
    memset(out,0,sizeof *out);parser s={json,0};int count=-1,n=0,matches=0,arrays=0;
    if(!take(&s,'{'))return -1;
    do{char k[64];if(!str(&s,k,sizeof k)||!take(&s,':'))return -1;
        if(!strcmp(k,"count")){if(count!=-1||!integer(&s,&count))return -1;}
        else if(!strcmp(k,"artists")){
            if(arrays++||!take(&s,'['))return -1;
            if(!take(&s,']')){do{if(++n>25||!artist_obj(&s,artist,&matches,out))return -1;if(take(&s,']'))goto array_done;}while(take(&s,','));return -1;}
        }else if(!skip(&s))return -1;
array_done:
        if(take(&s,'}')){ws(&s);if(*s.p||count<0||arrays!=1||count<n)return -1;return count==n&&matches==1&&out->id[0]?1:0;}
    }while(take(&s,','));return -1;
}

/* SPARQL JSON result bindings; refuse conflicting rows or truncated results. */
static int binding(parser *s,char *out,size_t cap){
    int seen=0;if(!take(s,'{'))return 0;
    do{char key[64];if(!str(s,key,sizeof key)||!take(s,':'))return 0;
        if(!strcmp(key,"value")){if(seen++||!str(s,out,cap))return 0;}
        else if(!skip(s))return 0;
        if(take(s,'}'))return seen==1;
    }while(take(s,','));return 0;
}
static int wd_row(parser *s,qz_wd_fact *f){
    if(!take(s,'{'))return 0;
    unsigned seen=0;
    do{char k[64];if(!str(s,k,sizeof k)||!take(s,':'))return 0;
        if(!strcmp(k,"item")){if((seen&1)||!binding(s,f->item,sizeof f->item))return 0;seen|=1;}
        else if(!strcmp(k,"kind")){if((seen&2)||!binding(s,f->kind,sizeof f->kind))return 0;seen|=2;}
        else if(!strcmp(k,"year")){if((seen&4)||!binding(s,f->year,sizeof f->year))return 0;seen|=4;}
        else if(!skip(s))return 0;
        if(take(s,'}'))return seen==7;
    }while(take(s,','));return 0;
}
static int wd_results(parser *s,qz_wd_fact *out,int *usable){
    if(!take(s,'{'))return 0;
    int found=0,n=0,conflict=0;
    do{char k[64];if(!str(s,k,sizeof k)||!take(s,':'))return 0;
        if(!strcmp(k,"bindings")){
            if(found++||!take(s,'['))return 0;
            if(!take(s,']')){do{qz_wd_fact row={0};if(++n>30||!wd_row(s,&row))return 0;
                if(n==1)*out=row;
                else if(strcmp(out->item,row.item)||strcmp(out->kind,row.kind)||strcmp(out->year,row.year))conflict=1;
                if(take(s,']'))goto array_done;
            }while(take(s,','));return 0;}
        }else if(!skip(s))return 0;
array_done:
        if(take(s,'}')){*usable=n>0&&n<30&&!conflict;return found==1;}
    }while(take(s,','));return 0;
}
int qz_wd_parse(const char *json,qz_wd_fact *out){
    if(!json||!out)return -1;
    memset(out,0,sizeof *out);parser s={json,0};int found=0,usable=0;
    if(!take(&s,'{'))return -1;
    do{char k[64];if(!str(&s,k,sizeof k)||!take(&s,':'))return -1;
        if(!strcmp(k,"results")){if(found++||!wd_results(&s,out,&usable))return -1;}
        else if(!skip(&s))return -1;
        if(take(&s,'}')){ws(&s);if(*s.p||found!=1)return -1;goto done;}
    }while(take(&s,','));return -1;
done:
    if(!usable)return 0;
    const char prefix[]="http://www.wikidata.org/entity/Q";
    if(strncmp(out->item,prefix,sizeof prefix-1))return 0;
    const char *id=out->item+sizeof prefix-1;
    if(!*id||strspn(id,"0123456789")!=strlen(id))return 0;
    if(strcmp(out->kind,"birth_year")&&strcmp(out->kind,"formation_year"))return 0;
    if(strlen(out->year)!=4||strspn(out->year,"0123456789")!=4||atoi(out->year)<1000||atoi(out->year)>2100)return 0;
    return 1;
}
