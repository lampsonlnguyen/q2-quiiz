#include "q2quiz/ui.h"
#include <stdio.h>
#include <string.h>
#include <stdlib.h>
#define ROUND_MS 20000u
static void next(qz_ui *u,unsigned now){
    if(u->count>=QZ_MAX_ROUND||u->session.answered>=u->session.limit){u->view=UI_RESULT;return;}
    qz_status s=qz_catalog_question(u->catalog,&u->rng,u->kind,u->ids,u->count,&u->question);
    if(s!=QZ_OK){
        if((s==QZ_EMPTY||s==QZ_UNAVAILABLE)&&u->session.answered){u->view=UI_RESULT;return;}
        snprintf(u->message,sizeof u->message,"%s",s==QZ_BUSY?"Library busy. Try again.":u->kind==QZ_FACT?"Not enough saved music facts. Try a library quiz.":u->kind>=QZ_MOVIE?"No eligible local trivia pack. Install entertainment.db.":"Not enough eligible songs.");
        u->view=UI_ERROR;return;
    }
    u->ids[u->count++]=u->question.id;u->selected=0;u->elapsed=0;u->started=now;u->view=UI_QUESTION;
}
void qz_ui_skip(qz_ui *u,unsigned now){if(u->view==UI_QUESTION)next(u,now);}
void qz_ui_init(qz_ui *u,qz_catalog *catalog,uint64_t seed){
    memset(u,0,sizeof *u);u->catalog=catalog;u->rng.state=seed;
}
static void confirm(qz_ui *u,unsigned now){
    if(u->view==UI_MENU){
        if(u->menu==12){u->quit=1;return;}
        if(u->menu==8){u->view=UI_SYNC_CONSENT;return;}
        if(!u->catalog&&u->menu<9){strcpy(u->message,"Music library unavailable.");u->view=UI_ERROR;return;}
        u->practice=u->menu==2;u->kind=u->menu==9?QZ_MOVIE:u->menu==10?QZ_TV:u->menu==11?QZ_ENTERTAINMENT:u->menu==7?QZ_FACT:u->menu==6?QZ_COVER:u->menu==3?QZ_TITLE:u->menu==4?QZ_AUDIO_ARTIST:u->menu==5?QZ_AUDIO_ALBUM:u->menu==1?QZ_ALBUM:QZ_ARTIST;
        qz_session_init(&u->session,10,u->practice);u->count=0;next(u,now);
    }else if(u->view==UI_SYNC_CONSENT){u->view=UI_SYNC_RUNNING;
    }else if(u->view==UI_SYNC_RUNNING){return;
    }else if(u->view==UI_QUESTION){
        unsigned elapsed=now-u->started;
        unsigned choice=(!u->practice&&elapsed>=ROUND_MS)?4:u->selected;
        qz_answer(&u->session,&u->question,choice,elapsed,ROUND_MS);
        strcpy(u->message,choice==u->question.correct?"Correct!":choice==4?"Time is up!":"Incorrect.");
        u->view=UI_FEEDBACK;
    }else if(u->view==UI_FEEDBACK)next(u,now);
    else u->view=UI_MENU;
}
void qz_ui_tick(qz_ui *u,unsigned now){
    if(u->view==UI_QUESTION){u->elapsed=now-u->started;if(!u->practice&&u->elapsed>=ROUND_MS)confirm(u,now);}
}
void qz_ui_input(qz_ui *u,const char *m,unsigned now){
    int n; char extra;
    if(!m)return;
    qz_ui_tick(u,now);
    if(sscanf(m,"w %d %c",&n,&extra)==1&&m[0]=='w'&&n>=-2000&&n<=2000){
        if(u->view!=UI_MENU&&u->view!=UI_QUESTION)return;
        u->wheel-=n;
        unsigned *sel=u->view==UI_MENU?&u->menu:&u->selected;
        unsigned nsel=u->view==UI_MENU?13:4;
        while(u->wheel>=50){*sel=(*sel+1)%nsel;u->wheel-=50;}
        while(u->wheel<=-50){*sel=(*sel+nsel-1)%nsel;u->wheel+=50;}
    }else if(sscanf(m,"k u %d %c",&n,&extra)==1&&m[0]=='k'){
        if(n==218)confirm(u,now);
        if(n==170){if(u->view==UI_MENU)u->quit=1;else u->view=UI_MENU;u->wheel=0;}
    }
}
