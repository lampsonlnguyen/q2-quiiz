#include "q2quiz/ui.h"
#include <assert.h>
#include <string.h>
qz_status qz_catalog_question(qz_catalog *c,qz_rng *r,qz_kind k,const uint64_t *x,size_t n,qz_question *q){(void)c;(void)r;(void)k;(void)x;*q=(qz_question){.id=n+1,.correct=1};return QZ_OK;}
int main(void){
    qz_ui u;int dummy;
    qz_ui_init(&u,(qz_catalog *)&dummy,1);
    qz_ui_input(&u,"k u 218",100);assert(u.view==UI_QUESTION);
    qz_ui_input(&u,"w -50",101);assert(u.selected==1);
    qz_ui_input(&u,"k u 218",102);assert(u.view==UI_FEEDBACK&&u.session.correct==1);
    qz_ui_input(&u,"k u 218",103);assert(u.view==UI_QUESTION);
    qz_ui_tick(&u,20103);assert(u.view==UI_FEEDBACK&&u.session.answered==2);
    qz_ui_input(&u,"k u 170",20104);assert(u.view==UI_MENU);
    qz_ui_input(&u,"w -100",20105);assert(u.menu==2);
    qz_ui_input(&u,"k u 218",20106);qz_ui_tick(&u,99999);assert(u.practice&&u.view==UI_QUESTION);
    qz_ui_input(&u,"k u 170",100000);assert(u.view==UI_MENU);
    qz_ui_input(&u,"w -100",100001);assert(u.menu==4);
    qz_ui_input(&u,"k u 218",100002);assert(u.kind==QZ_AUDIO_ARTIST);
    qz_ui_input(&u,"k u 170",100003);
    qz_ui_input(&u,"w -50",100004);assert(u.menu==5);
    qz_ui_input(&u,"k u 218",100005);assert(u.kind==QZ_AUDIO_ALBUM);
    qz_ui_input(&u,"k u 170",100006);
    qz_ui_input(&u,"w -50",100007);assert(u.menu==6);
    qz_ui_input(&u,"k u 218",100008);assert(u.kind==QZ_COVER);
    qz_ui_input(&u,"k u 170",100009);
    qz_ui_input(&u,"w -100",100010);assert(u.menu==8);
    qz_ui_input(&u,"k u 218",100011);assert(u.view==UI_SYNC_CONSENT);
    qz_ui_input(&u,"k u 170",100012);assert(u.view==UI_MENU);
    qz_ui_input(&u,"k u 218",100013);qz_ui_input(&u,"k u 218",100014);assert(u.view==UI_SYNC_RUNNING);
    qz_ui_init(&u,NULL,1);u.menu=9;
    qz_ui_input(&u,"k u 218",100015);assert(u.kind==QZ_MOVIE&&u.view==UI_QUESTION);
    qz_ui_input(&u,"k u 170",100016);u.menu=10;
    qz_ui_input(&u,"k u 218",100017);assert(u.kind==QZ_TV);
    qz_ui_init(&u,(qz_catalog *)&dummy,1);
    u.view=UI_QUESTION;u.kind=QZ_ARTIST;u.question.correct=1;
    strcpy(u.question.choices[1],"AB");qz_session_init(&u.session,10,0);u.started=100;
    qz_ui_format(&u,QZ_SPELL);assert(u.duration==60000);
    qz_ui_input(&u,"k u 218",101);assert(!strcmp(u.typed,"A"));
    qz_ui_input(&u,"w -50",102);qz_ui_input(&u,"k u 218",103);assert(!strcmp(u.typed,"AB"));
    qz_ui_input(&u,"k u 170",104);assert(!strcmp(u.typed,"A"));
    qz_ui_input(&u,"k u 218",105);u.keyboard=(unsigned)strlen(QZ_KEYS);
    qz_ui_input(&u,"k u 218",106);assert(u.view==UI_FEEDBACK&&u.session.correct==1);
    u.view=UI_QUESTION;u.started=200;strcpy(u.question.choices[1],"ABC");
    qz_ui_format(&u,QZ_MISSING);assert(!strcmp(u.typed,"A_C"));
    u.keyboard=1;qz_ui_input(&u,"k u 218",201);assert(!strcmp(u.typed,"ABC"));
    qz_ui_input(&u,"k u 218",202);assert(u.session.correct==2);
    u.view=UI_QUESTION;u.started=300;qz_ui_format(&u,QZ_BOOLEAN);
    u.selected=u.truth_choice==u.question.correct?0:1;qz_ui_input(&u,"k u 218",301);assert(u.session.correct==3);
    u.view=UI_QUESTION;u.started=400;qz_ui_format(&u,QZ_SPELL);qz_ui_tick(&u,60400);assert(u.view==UI_FEEDBACK&&u.session.answered==4);
    qz_ui_init(&u,(qz_catalog *)&dummy,1);u.menu=12;
    qz_ui_input(&u,"k u 218",70000);assert(u.view==UI_SETTINGS);
    qz_ui_input(&u,"k u 218",70001);assert(u.difficulty==QZ_EASY);
    qz_ui_input(&u,"w -50",70002);qz_ui_input(&u,"k u 218",70003);assert(u.round_length==20);
    qz_ui_input(&u,"w -50",70004);qz_ui_input(&u,"k u 218",70005);assert(u.variety==2);
    qz_ui_input(&u,"k u 170",70006);assert(u.view==UI_MENU);
    u.menu=0;qz_ui_input(&u,"k u 218",70007);assert(u.session.limit==20&&u.duration==30000);
    strcpy(u.question.choices[1],"AB");qz_ui_format(&u,QZ_SPELL);assert(u.duration==90000);
    strcpy(u.typed,"AB");u.typed_len=2;qz_ui_input(&u,"k u 171",70008);
    assert(u.view==UI_FEEDBACK&&u.session.correct==1);
    return 0;
}
