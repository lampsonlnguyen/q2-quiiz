#include "q2quiz/audio.h"
#include <assert.h>
int main(void){
    short pcm[512];
    for(int cue=QZ_CUE_RIGHT;cue<QZ_CUE_COUNT;cue++){
        unsigned offset=0,n;int nonzero=0;
        while((n=qz_cue_pcm((qz_cue)cue,offset,pcm,256))){
            assert(n<=256);
            for(unsigned i=0;i<n;i++){assert(pcm[2*i]==pcm[2*i+1]);assert(pcm[2*i]>=-9000&&pcm[2*i]<=9000);if(cue==QZ_CUE_THEME)assert(pcm[2*i]>=-2300&&pcm[2*i]<=2300);if(cue==QZ_CUE_CLICK||cue==QZ_CUE_KEY)assert(pcm[2*i]>=-3500&&pcm[2*i]<=3500);if(pcm[2*i])nonzero=1;}
            offset+=n;assert(offset<=(cue==QZ_CUE_THEME?352800u:44100u));
        }
        assert(nonzero&&offset>0);
        if(cue==QZ_CUE_THEME){assert(offset==352800);assert(qz_cue_pcm(QZ_CUE_THEME,offset-1,pcm,1)==1&&pcm[0]==0);assert(qz_cue_pcm(QZ_CUE_THEME,0,pcm,1)==1&&pcm[0]==0);}
    }
    assert(!qz_cue_pcm(QZ_CUE_NONE,0,pcm,256));
    return 0;
}
