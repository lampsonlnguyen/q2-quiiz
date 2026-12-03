/* Host harness; native UI will consume the same engine and catalog interfaces. */
#include "q2quiz/library.h"
#include <stdio.h>
#include <stdlib.h>
#include <time.h>
#include <string.h>
int main(int argc,char **argv){
    if(argc<2||argc>3){fprintf(stderr,"Usage: %s LIBRARY_DB [artist|album]\n",argv[0]);return 2;}
    qz_kind kind=QZ_ARTIST;
    if(argc==3){if(!strcmp(argv[2],"album"))kind=QZ_ALBUM;else if(strcmp(argv[2],"artist"))return 2;}
    qz_catalog *c=NULL;
    if(qz_catalog_open(&c,argv[1])!=QZ_OK){fputs("Cannot open compatible library\n",stderr);return 1;}
    qz_session session;qz_session_init(&session,10,1);
    qz_rng rng={(uint64_t)time(NULL)};
    uint64_t ids[QZ_MAX_ROUND];size_t count=0;
    while(session.answered<session.limit){
        qz_question q;
        qz_status rc=qz_catalog_question(c,&rng,kind,ids,count,&q);
        if(rc!=QZ_OK){
            if(rc==QZ_EMPTY&&count)break;
            fputs("Not enough eligible music or library unavailable.\n",stderr);
            qz_catalog_close(c);return 1;
        }
        printf("%s\n",q.prompt);
        for(unsigned i=0;i<4;i++)printf("%u. %s\n",i+1,q.choices[i]);
        char line[64];if(!fgets(line,sizeof line,stdin))break;
        char *end;long v=strtol(line,&end,10);
        if(end==line||v<1||v>4||(*end!='\n'&&*end!='\0')){puts("Invalid answer.");continue;}
        ids[count++]=q.id;
        qz_answer(&session,&q,(unsigned)v-1,0,0);
        printf("%s Correct answer: %s\n",(unsigned)v-1==q.correct?"Correct!":"Incorrect.",q.choices[q.correct]);
    }
    printf("Score: %u/%u\n",session.correct,session.answered);
    qz_catalog_close(c);return 0;
}
