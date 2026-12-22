#include "q2quiz/ui.h"
#include <assert.h>
#include <string.h>
qz_status qz_catalog_question(qz_catalog *c,qz_rng *r,qz_kind k,const uint64_t *x,size_t n,qz_question *q){(void)c;(void)r;(void)k;(void)x;*q=(qz_question){.id=n+1,.correct=1};return QZ_OK;}
static unsigned builtin_calls;
qz_status qz_builtin_music_question(qz_rng *r,const uint64_t *x,size_t n,qz_question *q){builtin_calls++;return qz_catalog_question(NULL,r,QZ_FACT,x,n,q);}
qz_status qz_synced_music_question(qz_rng *r,const uint64_t *x,size_t n,qz_question *q){return qz_catalog_question(NULL,r,QZ_FACT,x,n,q);}
int main(void){
    {char h[64];
     qz_ui_hint("Bohemian Rhapsody",h,sizeof h);assert(!strcmp(h,"B_______ R_______"));
     qz_ui_hint("(I Can't Get No) Satisfaction",h,sizeof h);assert(!strcmp(h,"(I C__'_ ___ __) ____________"));
     qz_ui_hint("Mind Ninja And Dance Night Til Kickstart",h,sizeof h);assert(!strcmp(h,"M___ N____ ___ _____ _____ ___ _________"));
     qz_ui_hint("1999",h,sizeof h);assert(!strcmp(h,"1___"));
     qz_ui_hint("\xc3\x89t\xc3\xa9 Song",h,sizeof h);assert(!strcmp(h,"\xc3\x89__ S___"));
     qz_ui_hint("Hello World",h,6);assert(!strcmp(h,"H____"));
     qz_ui q;memset(&q,0,sizeof q);q.view=UI_QUESTION;q.question.kind=QZ_TITLE;strcpy(q.question.audio_path,"/a.mp3");
     assert(qz_ui_hidden_choices(&q));q.view=UI_FEEDBACK;assert(!qz_ui_hidden_choices(&q));
     q.view=UI_QUESTION;q.question.kind=QZ_AUDIO_ARTIST;assert(qz_ui_hidden_choices(&q));q.question.kind=QZ_AUDIO_ALBUM;assert(qz_ui_hidden_choices(&q));
     q.question.kind=QZ_ARTIST;assert(!qz_ui_hidden_choices(&q));q.question.kind=QZ_AUDIO_ARTIST;q.question.audio_path[0]=0;assert(!qz_ui_hidden_choices(&q));}

    qz_ui u;int dummy;
    qz_ui_init(&u,(qz_catalog *)&dummy,1);
    qz_ui_input(&u,"k u 218",100);assert(u.view==UI_QUESTION);
    qz_ui_input(&u,"w -50",101);assert(u.selected==1);
    qz_ui_input(&u,"k u 218",102);assert(u.view==UI_FEEDBACK&&u.session.correct==1);
    qz_ui_input(&u,"k u 218",103);assert(u.view==UI_QUESTION);
    qz_ui_tick(&u,20103);assert(u.view==UI_FEEDBACK&&u.session.answered==2);
    qz_ui_input(&u,"k u 170",20104);assert(u.view==UI_MENU);
    qz_ui_input(&u,"w -100",20105);assert(u.menu==2);
    qz_ui_input(&u,"k u 218",20106);assert(u.view==UI_PRACTICE);qz_ui_input(&u,"k u 218",20107);qz_ui_tick(&u,99999);assert(u.practice&&u.view==UI_QUESTION);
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
    qz_ui_init(&u,(qz_catalog *)&dummy,1);u.view=UI_HOME;u.home_row=3;
    qz_ui_input(&u,"k u 218",70000);assert(u.view==UI_SETTINGS);
    qz_ui_input(&u,"k u 218",70001);assert(u.difficulty==QZ_EASY);
    qz_ui_input(&u,"w -50",70002);qz_ui_input(&u,"k u 218",70003);assert(u.round_length==20);
    qz_ui_input(&u,"w -50",70004);qz_ui_input(&u,"k u 218",70005);assert(u.variety==2);
    qz_ui_input(&u,"k u 170",70006);assert(u.view==UI_HOME);
    u.home_row=1;qz_ui_input(&u,"k u 218",70006);assert(u.view==UI_MENU);
    u.menu=0;qz_ui_input(&u,"k u 218",70007);assert(u.session.limit==20&&u.duration==30000);
    strcpy(u.question.choices[1],"AB");qz_ui_format(&u,QZ_SPELL);assert(u.duration==90000);
    strcpy(u.typed,"AB");u.typed_len=2;qz_ui_input(&u,"k u 171",70008);
    assert(u.view==UI_FEEDBACK&&u.session.correct==1);
    qz_ui_init(&u,(qz_catalog *)&dummy,7);u.menu=13;
    qz_ui_daily_date(&u,20261203);u.daily_available=1;u.daily_kind=QZ_ARTIST;
    qz_ui_input(&u,"k u 218",80000);assert(u.view==UI_DAILY);
    qz_ui_input(&u,"k u 218",80001);assert(u.daily&&!u.practice&&u.session.limit==10);
    uint64_t daily_seed=u.rng.state;
    qz_ui_input(&u,"k u 170",80002);qz_ui_input(&u,"k u 218",80003);
    u.daily_row=1;qz_ui_input(&u,"k u 218",80004);
    assert(u.daily&&u.practice&&u.rng.state==daily_seed);
    qz_ui_tick(&u,999999);assert(u.view==UI_QUESTION);
    qz_ui_init(&u,NULL,1);u.menu=2;qz_ui_input(&u,"k u 218",1);assert(u.view==UI_PRACTICE);u.practice_row=QZ_MOVIE;qz_ui_input(&u,"k u 218",2);assert(u.view==UI_QUESTION&&u.kind==QZ_MOVIE&&u.practice);
    u.practice=0;u.media_wait=1;u.started=0;qz_ui_tick(&u,100000);assert(u.view==UI_QUESTION);qz_ui_input(&u,"k u 218",100000);assert(u.view==UI_QUESTION);qz_ui_media_ready(&u,100001);assert(!u.media_wait&&u.started==100001);qz_ui_tick(&u,100002);assert(u.elapsed==1);
    qz_ui_init(&u,NULL,1);u.menu=17;qz_ui_input(&u,"k u 218",1);assert(u.kind==QZ_GEOGRAPHY&&u.view==UI_QUESTION);
    qz_ui_init(&u,NULL,1);u.view=UI_HOME;u.home_row=4;qz_ui_input(&u,"k u 218",1);assert(u.quit);
    qz_ui_init(&u,NULL,1);u.view=UI_HOME;u.home_row=3;qz_ui_input(&u,"k u 218",2);assert(u.view==UI_SETTINGS&&u.settings_row==0);
    qz_ui_input(&u,"w 50",3);assert(u.settings_row==QZ_SETTINGS_COUNT-1);
    qz_ui_input(&u,"w 50",4);assert(u.settings_row==5);
    qz_ui_input(&u,"k u 218",5);assert(u.view==UI_ABOUT&&!u.about_page);
    qz_ui_input(&u,"w -50",6);assert(u.about_page==1);qz_ui_input(&u,"k u 218",7);assert(!u.about_page);
    qz_ui_input(&u,"k u 170",8);assert(u.view==UI_SETTINGS&&u.settings_row==5);
    qz_ui_input(&u,"k u 170",9);assert(u.view==UI_HOME&&u.home_row==3);
    qz_ui_input(&u,"k u 218",10);assert(u.view==UI_SETTINGS&&u.settings_row==0);
    u.settings_row=QZ_SETTINGS_COUNT-1;qz_ui_input(&u,"k u 218",11);assert(u.view==UI_HOME&&u.home_row==3);
    qz_ui_init(&u,NULL,1);u.view=UI_QUESTION;u.practice=1;u.kind=QZ_MOVIE;
    u.question.correct=1;strcpy(u.question.choices[1],"ÁB");qz_session_init(&u.session,10,1);
    qz_ui_format(&u,QZ_MISSING);assert(u.format==QZ_SPELL);
    u.keyboard=qz_ui_key_count(&u)-1;qz_ui_input(&u,"k u 218",1);assert(u.keyboard_page==1);
    u.keyboard=0xe1-0xc0;qz_ui_input(&u,"k u 218",2);assert(!strcmp(u.typed,"á")&&u.typed_len==2);
    qz_ui_input(&u,"k u 170",3);assert(!u.typed_len&&!u.typed[0]);
    qz_ui_input(&u,"k u 218",4);u.keyboard_page=0;u.keyboard=1;qz_ui_input(&u,"k u 218",5);
    qz_ui_input(&u,"k u 171",6);assert(u.session.correct==1);
    u.view=UI_QUESTION;strcpy(u.question.choices[1],"日本");qz_ui_format(&u,QZ_SPELL);assert(u.format==QZ_MULTIPLE);
    qz_ui_init(&u,(qz_catalog *)&dummy,1);u.menu=22;qz_ui_input(&u,"k u 218",1);assert(u.view==UI_SURVIVAL);
    qz_ui_input(&u,"k u 218",2);assert(u.survival&&!u.practice&&u.lives==3&&u.session.limit==20);
    qz_ui_input(&u,"w -50",3);qz_ui_input(&u,"k u 218",4);assert(u.lives==3&&u.session.correct==1);
    qz_ui_input(&u,"k u 218",5);qz_ui_input(&u,"k u 218",6);assert(u.lives==2);
    qz_ui_input(&u,"k u 218",7);qz_ui_tick(&u,20007);assert(u.lives==1);
    qz_ui_input(&u,"k u 218",20008);qz_ui_input(&u,"k u 218",20009);assert(!u.lives);
    qz_ui_input(&u,"k u 218",20010);assert(u.view==UI_RESULT);
    assert(u.history_count==4&&u.history[0].correct&&!u.history[1].correct);
    u.result_row=1;qz_ui_input(&u,"k u 218",20011);assert(u.view==UI_REVIEW&&u.review_row==1);
    qz_ui_input(&u,"k u 170",20012);assert(u.view==UI_RESULT);
    u.result_row=2;qz_ui_input(&u,"k u 218",20013);assert(u.replay&&u.practice&&u.question.id==u.history[0].question.id);
    qz_ui_init(&u,(qz_catalog *)&dummy,1);u.view=UI_HOME;u.home_row=2;qz_ui_input(&u,"k u 218",1);assert(u.view==UI_MULTIPLAYER);
    qz_ui_input(&u,"w -50",1);assert(u.practice_row==1);qz_ui_input(&u,"w 50",1);assert(u.practice_row==0);
    qz_ui_input(&u,"k u 218",2);assert(u.view==UI_HANDOFF&&u.player==0);
    qz_ui_input(&u,"k u 218",3);qz_ui_input(&u,"w -50",4);qz_ui_input(&u,"k u 218",5);
    assert(u.player_points[0]>0&&u.player_points[1]==0);
    qz_ui_input(&u,"k u 218",6);assert(u.view==UI_HANDOFF&&u.player==1);
    qz_ui_input(&u,"k u 218",7);assert(u.view==UI_QUESTION);
    /* Skipping an unavailable song neither scores nor uses a turn/slot. */
    unsigned player=u.player,score=u.session.score,answered=u.session.answered;
    uint64_t failed=u.question.id;
    qz_ui_skip(&u,8);assert(u.view==UI_QUESTION&&u.question.id!=failed&&u.player==player);
    assert(u.session.score==score&&u.session.answered==answered&&u.count==2&&u.seen_count==3);
    qz_ui_input(&u,"k u 170",9);assert(u.view==UI_HOME);
    qz_ui_input(&u,"k u 218",10);assert(u.view==UI_MULTIPLAYER);
    u.practice_row=QZ_KIND_COUNT;qz_ui_input(&u,"k u 218",11);assert(u.view==UI_HOME);
    qz_ui_init(&u,(qz_catalog *)&dummy,1);u.menu=3;u.round_length=20;
    qz_ui_input(&u,"k u 218",1);assert(u.view==UI_QUESTION);
    for(unsigned i=0;i<25;i++)qz_ui_skip(&u,2+i);
    assert(u.view==UI_QUESTION&&u.count==1&&u.seen_count==26&&!u.session.answered);
    for(unsigned i=0;i<20;i++){
        qz_ui_media_ready(&u,100+i*3);u.selected=u.question.correct;
        qz_ui_input(&u,"k u 218",101+i*3);assert(u.view==UI_FEEDBACK);
        qz_ui_input(&u,"k u 218",102+i*3);
    }
    assert(u.view==UI_RESULT&&u.session.answered==20&&u.history_count==20);
    qz_ui_init(&u,(qz_catalog *)&dummy,1);u.menu=3;qz_ui_input(&u,"k u 218",1);
    for(unsigned i=0;i<QZ_MAX_SKIPS;i++)qz_ui_skip(&u,2+i);
    assert(u.view==UI_ERROR&&!u.session.answered);
    qz_ui_init(&u,NULL,1);u.view=UI_HOME;qz_ui_input(&u,"w 50",1);assert(u.home_row==QZ_HOME_COUNT-1);
    qz_ui_input(&u,"w -50",2);assert(u.home_row==0);
    u.home_row=1;qz_ui_input(&u,"k u 218",3);
    qz_ui_input(&u,"w 50",4);assert(u.menu==QZ_MENU_COUNT-1);
    /* Home: Quick Play mixes types without repeating one twice running; Game Modes opens the list. */
    qz_ui_init(&u,(qz_catalog *)&dummy,3);u.view=UI_HOME;
    qz_ui_input(&u,"w -50",1);assert(u.home_row==1);qz_ui_input(&u,"k u 218",2);assert(u.view==UI_MENU&&!u.mix);
    qz_ui_input(&u,"k u 170",3);assert(u.view==UI_HOME);
    qz_ui_input(&u,"w 50",4);assert(u.home_row==0);qz_ui_input(&u,"k u 218",5);
    assert(u.view==UI_QUESTION&&u.mix&&u.session.limit==10);
    for(unsigned i=0,t=6;i<9;i++){qz_kind before=u.kind;qz_ui_input(&u,"k u 218",t++);qz_ui_input(&u,"k u 218",t++);assert(u.view==UI_QUESTION&&u.kind!=before);}
    qz_ui_input(&u,"k u 218",50);qz_ui_input(&u,"k u 218",51);assert(u.view==UI_RESULT);
    qz_ui_input(&u,"k u 218",52);assert(u.view==UI_HOME);
    qz_ui_input(&u,"k u 170",53);assert(u.quit);
    /* With all ordinary sources available, generic questions must remain
     * near five percent over many deterministic rounds, not enter twice. */
    builtin_calls=0;
    for(unsigned seed=1;seed<=500;seed++){
        qz_ui_init(&u,(qz_catalog *)&dummy,seed*UINT64_C(0x9e3779b97f4a7c15));
        u.view=UI_HOME;u.round_length=20;u.variety=0;
        qz_ui_input(&u,"k u 218",0);
        for(unsigned i=0;i<20;i++){
            assert(u.view==UI_QUESTION);qz_ui_media_ready(&u,i*3+1);
            u.selected=u.question.correct;qz_ui_input(&u,"k u 218",i*3+2);
            assert(u.view==UI_FEEDBACK);qz_ui_input(&u,"k u 218",i*3+3);
        }
        assert(u.view==UI_RESULT);
    }
    assert(builtin_calls>=300&&builtin_calls<=650);
    return 0;
}
