#include "q2quiz/engine.h"
#include <assert.h>
int main(void){
    qz_rng a={42},b={42};
    for(int i=0;i<10000;i++){unsigned x=qz_random(&a,4);assert(x<4&&x==qz_random(&b,4));}
    qz_session s; qz_question q={.correct=2};
    assert(qz_session_init(&s,3,0)==QZ_OK);
    assert(qz_answer(&s,&q,2,0,10000)==QZ_OK&&s.score==210);
    assert(qz_answer(&s,&q,2,10000,10000)==QZ_OK&&s.streak==0&&s.correct==1);
    assert(qz_answer(&s,&q,4,0,10000)==QZ_OK);
    assert(qz_answer(&s,&q,2,0,10000)==QZ_INVALID);
    return 0;
}
