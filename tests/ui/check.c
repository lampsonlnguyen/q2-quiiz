#include "q2quiz/ui.h"
#include <assert.h>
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
    return 0;
}
