#include "q2quiz/state.h"
#include <assert.h>
int main(int argc,char **argv){
    assert(argc==2);const char *path=argv[1];
    qz_ui u={.difficulty=QZ_HARD,.round_length=5,.variety=2,.sound=1,.soundtrack=1,.kind=QZ_MOVIE};
    assert(!qz_settings_save(path,&u));
    qz_ui v={0};assert(!qz_settings_load(path,&v));
    assert(v.difficulty==QZ_HARD&&v.round_length==5&&v.variety==2&&v.sound==1&&v.soundtrack==1);
    u.soundtrack=0;assert(!qz_settings_save(path,&u));assert(!qz_settings_load(path,&v)&&!v.soundtrack&&v.sound);
    u.session=(qz_session){.limit=5,.answered=5,.correct=4,.score=800};
    assert(!qz_record_save(path,&u));
    u.session.score=600;u.session.correct=3;assert(!qz_record_save(path,&u));
    u.practice=1;assert(!qz_record_save(path,&u));u.practice=0;
    u.session.answered=3;assert(!qz_record_save(path,&u));
    qz_record r;assert(!qz_record_load(path,QZ_MOVIE,QZ_HARD,5,2,&r));
    assert(r.points==800&&r.correct==4&&r.played==2);
    assert(!qz_record_load(path,QZ_MOVIE,QZ_EASY,5,2,&r)&&r.played==0);
    u.day=20261203;u.daily=1;u.kind=QZ_ARTIST;
    u.session=(qz_session){.limit=10,.answered=10,.correct=8,.score=1500};
    assert(!qz_daily_save(path,&u));
    u.session.score=1900;assert(!qz_daily_save(path,&u));
    v.day=u.day;assert(!qz_daily_load(path,&v)&&v.daily_done&&v.daily_points==1500);
    v.day=20261204;assert(!qz_daily_load(path,&v)&&!v.daily_done);
    qz_stats stats;assert(!qz_stats_load(path,&stats));
    assert(stats.rounds==3&&stats.answered==20&&stats.correct==15&&stats.daily==1&&stats.points==2900);
    assert(qz_achievements(&stats)==1u);
    u.daily=0;u.session=(qz_session){.limit=5,.answered=5,.correct=5,.score=1000};u.peak_streak=5;u.typed_correct=2;
    assert(!qz_record_save(path,&u));
    assert(!qz_stats_load(path,&stats)&&stats.perfect==1&&stats.streak==5&&stats.typed==2);
    assert((qz_achievements(&stats)&7u)==7u);
    u.kind=QZ_MOVIE;u.active_pack=1;u.session.score=900;
    assert(!qz_record_save(path,&u));
    assert(!qz_record_load_slot(path,QZ_MOVIE,QZ_HARD,5,2,1,&r)&&r.points==900&&r.played==1);
    assert(!qz_record_load_slot(path,QZ_MOVIE,QZ_HARD,5,2,2,&r)&&r.played==0);
    assert(!qz_record_load(path,QZ_MOVIE,QZ_HARD,5,2,&r)&&r.points==800&&r.played==2);
    u.kind=QZ_ARTIST;assert(!qz_record_save(path,&u));
    assert(!qz_record_load_slot(path,QZ_ARTIST,QZ_HARD,5,2,3,&r)&&r.played==2);
    u.kind=QZ_MOVIE;u.active_pack=1;u.survival=1;u.view=UI_RESULT;
    u.session=(qz_session){.limit=20,.answered=6,.correct=3,.score=500};
    assert(!qz_survival_save(path,&u));
    assert(!qz_survival_load(path,QZ_MOVIE,QZ_HARD,2,1,&r)&&r.points==500&&r.played==1);
    assert(!qz_survival_load(path,QZ_MOVIE,QZ_HARD,2,2,&r)&&r.played==0);
    assert(!qz_record_load_slot(path,QZ_MOVIE,QZ_HARD,5,2,1,&r)&&r.points==900);
    return 0;
}
