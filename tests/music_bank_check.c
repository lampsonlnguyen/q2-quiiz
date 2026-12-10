#include "q2quiz/ui.h"
#include <assert.h>
#include <stdlib.h>
#include <string.h>
int main(void){
    assert(!setenv("QUIIZ_FACTS","/nonexistent/quiiz-facts.db",1));
    assert(!setenv("QUIIZ_PACK","/nonexistent/quiiz-pack.db",1));
    qz_rng r={1};qz_question q;
    uint64_t ids[1024];size_t n=0;
    while(qz_builtin_music_question(&r,ids,n,&q)==QZ_OK){
        assert(n<1024&&q.kind==QZ_FACT&&q.correct<4&&q.prompt[0]&&!q.audio_path[0]&&!q.cover_path[0]);
        for(size_t j=0;j<n;j++)assert(ids[j]!=q.id);
        for(unsigned j=0;j<4;j++){assert(q.choices[j][0]);for(unsigned k=0;k<j;k++)assert(strcmp(q.choices[j],q.choices[k]));}
        ids[n++]=q.id;
    }
    assert(n>=200);
    qz_ui u;qz_ui_init(&u,NULL,123);u.view=UI_HOME;u.round_length=20;u.variety=0;
    qz_ui_input(&u,"k u 218",0);assert(u.view==UI_QUESTION&&u.kind==QZ_FACT);
    for(unsigned i=0;i<20;i++){assert(u.view==UI_QUESTION&&u.kind==QZ_FACT&&!u.media_wait);u.selected=u.question.correct;qz_ui_input(&u,"k u 218",2*i+1);assert(u.view==UI_FEEDBACK);qz_ui_input(&u,"k u 218",2*i+2);}
    assert(u.view==UI_RESULT&&u.session.answered==20&&u.session.correct==20);
    qz_ui_init(&u,NULL,42);u.menu=7;qz_ui_input(&u,"k u 218",1);assert(u.view==UI_QUESTION&&u.kind==QZ_FACT);
    qz_ui_init(&u,NULL,42);u.view=UI_MULTIPLAYER;u.practice_row=QZ_FACT;qz_ui_input(&u,"k u 218",1);assert(u.view==UI_HANDOFF);qz_ui_input(&u,"k u 218",2);assert(u.view==UI_QUESTION&&u.kind==QZ_FACT);
    qz_ui_init(&u,NULL,42);u.view=UI_DAILY;u.day=20261209;u.daily_kind=QZ_FACT;u.daily_available=1;qz_ui_input(&u,"k u 218",1);assert(u.view==UI_QUESTION&&u.kind==QZ_FACT);
    return 0;
}
