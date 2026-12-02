#include "q2quiz/engine.h"
uint32_t qz_random(qz_rng *r, uint32_t bound) {
    if (!bound) return 0;
    uint32_t v, threshold=(uint32_t)(0u-bound)%bound;
    do {
        uint64_t x=r->state?r->state:UINT64_C(0x9e3779b97f4a7c15);
        x^=x>>12; x^=x<<25; x^=x>>27; r->state=x;
        v=(uint32_t)((x*UINT64_C(2685821657736338717))>>32);
    } while(v<threshold);
    return v%bound;
}
qz_status qz_session_init(qz_session *s,unsigned limit,int practice) {
    if(!s || !limit || limit>QZ_MAX_ROUND) return QZ_INVALID;
    *s=(qz_session){.limit=limit,.practice=!!practice}; return QZ_OK;
}
qz_status qz_answer(qz_session *s,const qz_question *q,unsigned choice,unsigned elapsed,unsigned duration) {
    if(!s || !q || q->correct>=4 || choice>4 || s->answered>=s->limit || (!s->practice && !duration)) return QZ_INVALID;
    s->answered++;
    if(choice==q->correct && (s->practice || elapsed<duration)) {
        s->correct++; s->streak++;
        if(!s->practice) s->score+=100+(unsigned)(100ULL*(duration-elapsed)/duration)+10*(s->streak>5?5:s->streak);
    } else s->streak=0;
    return QZ_OK;
}
