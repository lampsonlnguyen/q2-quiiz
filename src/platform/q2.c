/* Q2 framebuffer and input protocol reference: q2-pod patch/addon.c, q2-arcade platform_q2.c.
 * Native landscape view: 375x320, physical panel 320x375. */
#ifndef _GNU_SOURCE
#define _GNU_SOURCE
#endif
#include "q2quiz/ui.h"
#include "q2quiz/audio.h"
#include "q2quiz/cover.h"
#include "q2quiz/sync_job.h"
#include "q2quiz/state.h"
#include "q2quiz/pack.h"
#include "q2quiz/pack_job.h"
#define PACK_DIR "/mnt/mmc/.quiiz"
#define PACK_STAGE "/mnt/mmc/.quiiz/incoming.db"
#define STATE_PATH "/mnt/mmc/.quiiz/state.db"
#include <linux/fb.h>
#include <sys/mman.h>
#include <sys/ioctl.h>
#include <sys/socket.h>
#include <sys/un.h>
#include <poll.h>
#include <fcntl.h>
#include <unistd.h>
#include <signal.h>
#include <time.h>
#include <stdio.h>
#include <string.h>
#include <stdint.h>
#include <errno.h>
#include "glyphs.h"
#include "title.h"
#define SOCK "/tmp/q2-quiiz.input.sock"
#define W 375
#define H 320
static volatile sig_atomic_t stop;
static void term(int sig){(void)sig;stop=1;}
static unsigned now_ms(void){struct timespec t;clock_gettime(CLOCK_MONOTONIC,&t);return (unsigned)t.tv_sec*1000u+(unsigned)t.tv_nsec/1000000u;}
static uint32_t *fb;
static unsigned stride;
static void rect(int x,int y,int w,int h,uint32_t color){
    if(w<=0||h<=0)return;
    int right=x+w<W?x+w:W,bottom=y+h<H?y+h:H;
    if(x<0)x=0;
    if(y<0)y=0;
    if(x>=right||y>=bottom)return;
    for(int a=x;a<right;a++){
        uint32_t *dst=fb+(size_t)a*stride+H-bottom;
        for(int b=y;b<bottom;b++)*dst++=color;
    }
}
/* Firmware font fallback, inspired by Carbon-66/Q2-Hero src/sysfont.c.
 * Only the trusted stock font is mapped; fixed 128-slot cache uses ~32 KiB. */
#include <sys/stat.h>
#define STBTT_STATIC
#define STB_TRUETYPE_IMPLEMENTATION
#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Wunused-function"
#include "third_party/stb_truetype.h"
#pragma clang diagnostic pop
static stbtt_fontinfo sysfont;
static void *font_map=MAP_FAILED;
static size_t font_len;
static int font_tried,font_ok;
static struct {unsigned cp;int valid;unsigned char pixels[16*16];} font_cache[128];
static int font_open(void){
    if(font_tried)return font_ok;
    font_tried=1;
    int fd=open("/release/assets/default/raw/fonts/default.ttf",O_RDONLY|O_CLOEXEC);
    if(fd<0)return 0;
    struct stat st;
    if(!fstat(fd,&st)&&st.st_size>=12&&st.st_size<=64*1024*1024){
        font_len=(size_t)st.st_size;
        font_map=mmap(NULL,font_len,PROT_READ,MAP_PRIVATE,fd,0);
    }
    close(fd);
    if(font_map==MAP_FAILED)return 0;
    int off=stbtt_GetFontOffsetForIndex(font_map,0);
    if(off>=0&&(size_t)off<font_len)font_ok=stbtt_InitFont(&sysfont,font_map,off);
    return font_ok;
}
static int fallback_glyph(int x,int y,unsigned cp,uint32_t color){
    if(!font_open())return 0;
    unsigned slot=(cp*2654435761u)%128;
    if(font_cache[slot].cp!=cp){
        font_cache[slot].cp=cp; font_cache[slot].valid=0;
        memset(font_cache[slot].pixels,0,256);
        int glyph=stbtt_FindGlyphIndex(&sysfont,(int)cp);
        if(glyph){
            float scale=stbtt_ScaleForMappingEmToPixels(&sysfont,14);
            int x0,y0,x1,y1;
            stbtt_GetGlyphBitmapBox(&sysfont,glyph,scale,scale,&x0,&y0,&x1,&y1);
            int w=x1-x0,h=y1-y0;
            if(w>=0&&h>=0&&w<=16&&h<=16){
                unsigned char pix[256]={0};
                if(w&&h)stbtt_MakeGlyphBitmap(&sysfont,pix,w,h,w,scale,scale,glyph);
                for(int j=0;j<h;j++)for(int i=0;i<w;i++){
                    int xx=(16-w)/2+i,yy=13+y0+j;
                    if(xx>=0&&xx<16&&yy>=0&&yy<16)font_cache[slot].pixels[yy*16+xx]=pix[j*w+i];
                }
                font_cache[slot].valid=1;
            }
        }
    }
    if(!font_cache[slot].valid)return 0;
    for(int j=0;j<16;j++)for(int i=0;i<16;i++)
        if(font_cache[slot].pixels[j*16+i]>=96)rect(x+i,y+j,1,1,color);
    return 1;
}
static unsigned utf8_next(const char **p){
    const unsigned char *s=(const unsigned char *)*p;
    unsigned cp=*s++,n=0,min=0;
    if(cp<128){*p=(const char *)s;return cp;}
    if(cp>=0xc2&&cp<=0xdf){cp&=31;n=1;min=128;}
    else if(cp>=0xe0&&cp<=0xef){cp&=15;n=2;min=2048;}
    else if(cp>=0xf0&&cp<=0xf4){cp&=7;n=3;min=65536;}
    else {*p=(const char *)s;return '?';}
    while(n--){if((*s&0xc0)!=0x80){*p=(const char *)s;return '?';}cp=(cp<<6)|(*s++&63);}
    *p=(const char *)s;
    return cp<min||cp>0x10ffff||(cp>=0xd800&&cp<=0xdfff)?'?':cp;
}
static int builtin_index(unsigned ch){
    return ch>=32&&ch<=126?(int)ch-32:ch>=160&&ch<=591?95+(int)ch-160:ch>=0x370&&ch<0x530?527+(int)ch-0x370:ch>=0x1ea0&&ch<=0x1ef9?975+(int)ch-0x1ea0:-1;
}
static int glyph_width(unsigned ch){return builtin_index(ch)>=0?12:16;}
static void text(int x,int y,const char *s,uint32_t c,int max){
    for(int i=0;*s&&i<max;i++){
        unsigned ch=utf8_next(&s);
        int gi=builtin_index(ch),width=glyph_width(ch);
        if(x+width>W)break;
        if(gi<0&&fallback_glyph(x,y,ch,c)){x+=width;continue;}
        if(gi<0)gi='?'-32;
        for(int row=0;row<16;row++)for(int col=0;col<8;col++)
            if(glyphs[gi][row]&(1u<<col))rect(x+col,y+row,1,1,c);
        x+=width;
    }
}
static void title_screen(int loading){
    rect(0,0,W,H,0x0c0825);
    for(int x=0;x<W;x++)for(int y=263;y>=0;y--){
        uint16_t p=title_pixels[y*W+x];
        unsigned r=(p>>11)&31,g=(p>>5)&63,b=p&31;
        fb[x*stride+H-1-y]=((r*255/31)<<16)|((g*255/63)<<8)|(b*255/31);
    }
    if(loading){
        text(100,279,"Loading library...",0xffffff,18);
        rect(35,304,305,5,0x332b52);
        rect(35,304,102,5,0x71ceef);
    }else text(70,285,"Press Centre to Start",0xffffff,21);
}
/* Break on a word boundary where possible, without splitting UTF-8.
 * Hard-wrap long unspaced strings and visibly mark clipped final lines. */
static void wrap_box(int x,int y,const char *s,uint32_t c,int width,int lines,int pitch){
    for(int line=0;line<lines&&*s;line++){
        while(*s==' ')s++;
        if(!*s)break;
        const char *end=s,*space=NULL;int used=0;
        while(*end){
            const char *next=end;unsigned cp=utf8_next(&next);
            int advance=glyph_width(cp);
            if(used+advance>width||next-s>120)break;
            if(cp==' ')space=end;
            used+=advance;end=next;
        }
        if(end==s)break;
        char buf[128];size_t n;
        if(*end&&line+1==lines){
            end=s;used=0;
            while(*end){
                const char *next=end;unsigned cp=utf8_next(&next);
                if(used+glyph_width(cp)+36>width||next-s>120)break;
                used+=glyph_width(cp);end=next;
            }
            n=(size_t)(end-s);memcpy(buf,s,n);memcpy(buf+n,"...",4);
            text(x,y+line*pitch,buf,c,120);break;
        }
        if(*end&&space&&space>s)end=space;
        n=(size_t)(end-s);memcpy(buf,s,n);buf[n]=0;
        text(x,y+line*pitch,buf,c,120);s=end;
    }
}
static void wrap(int x,int y,const char *s,uint32_t c){
    wrap_box(x,y,s,c,W-x-12,3,19);
}
/* Q2 Pod docs/librespot.md: Q2_POPUP supplies final screen RGB colours.
 * Mixtape uses native browse pages; this full-screen game keeps its own layout. */
#include <stdlib.h>
static struct {
    uint32_t bg,fg,sel,selected_ink,dim,header,accent,row,good,bad,good_ink,bad_ink;
} theme={0x101a2b,0xffffff,0x1766aa,0xffffff,0xaac7dd,0x203b5c,0x71ceef,0x233349,0x24764a,0x923f46,0x71e7a1,0xff9696};
static uint32_t mix_rgb(uint32_t a,uint32_t b,unsigned weight){
    uint32_t out=0;
    for(unsigned shift=0;shift<=16;shift+=8)
        out|=((((a>>shift)&255)*(100-weight)+((b>>shift)&255)*weight)/100)<<shift;
    return out;
}
static void theme_init(void){
    const char *env=getenv("Q2_POPUP");
    char style[16],hex[6][7];
    if(!env||sscanf(env,"%15s %6s %6s %6s %6s %6s %6s",style,hex[0],hex[1],hex[2],hex[3],hex[4],hex[5])!=7)return;
    if(strcmp(style,"minimal")&&strcmp(style,"modern")&&strcmp(style,"classic"))return;
    uint32_t rgb[6];
    for(int i=0;i<6;i++){
        if(strlen(hex[i])!=6||strspn(hex[i],"0123456789abcdefABCDEF")!=6)return;
        rgb[i]=(uint32_t)strtoul(hex[i],NULL,16);
    }
    theme.bg=rgb[0];theme.fg=rgb[3];theme.sel=rgb[4];theme.selected_ink=rgb[5];
    theme.row=mix_rgb(theme.bg,theme.fg,9);
    theme.header=mix_rgb(theme.bg,theme.fg,13);
    theme.dim=mix_rgb(theme.bg,theme.fg,76);
    theme.accent=theme.sel;
    unsigned luma=((theme.bg>>16)*299+((theme.bg>>8)&255)*587+(theme.bg&255)*114)/1000;
    if(luma>=128){theme.good_ink=0x145c37;theme.bad_ink=0x8b2732;}
}
static uint32_t row_ink(uint32_t color){
    if(color==theme.sel)return theme.selected_ink;
    if(color==theme.good||color==theme.bad)return 0xffffff;
    return theme.fg;
}
static void render(const qz_ui *u,const qz_cover *cover,const qz_sync_job *job){
    const uint32_t bg=theme.bg,fg=theme.fg,sel=theme.sel,dim=theme.dim;
    rect(0,0,W,H,bg);rect(0,0,W,34,theme.header);text(12,9,"QU",fg,2);text(36,9,"II",theme.accent,2);text(60,9,"Z",fg,1);
    if(u->view==UI_MENU){
        static const char *items[]={"Artist Quiz","Album Quiz","Practice","Name That Song","Name That Artist","Name That Album","Album Cover Quiz","Music History","Sync Music Trivia","Movies","TV Shows","Entertainment Mix","Settings","High Scores","Daily Challenge","Achievements","Quiz Packs","General Knowledge","Geography","History","Science","Sports","All Trivia","Survival","Multiplayer","Exit"};
        static const char *groups[]={"My Library","My Library","Practice","My Library","My Library","My Library","My Library","Music Trivia","Music Trivia","Entertainment","Entertainment","Entertainment","Options","Records","Daily Challenge","Records","Options","Trivia","Trivia","Trivia","Trivia","Trivia","Trivia","Challenge","Challenge","Options"};
        char page[16];
        snprintf(page,sizeof page,"%u / 26",u->menu+1);
        text(12,44,groups[u->menu],dim,22);text(275,44,page,dim,8);
        int first=(int)u->menu-3;
        if(first<0)first=0;
        if(first>19)first=19;
        for(int i=0;i<7;i++){
            int index=first+i,y=68+i*30;
            int active=index==(int)u->menu;
            rect(10,y,355,27,active?sel:theme.row);
            if(active)rect(10,y,4,27,theme.accent);
            text(24,y+6,items[index],active?theme.selected_ink:fg,26);
            if(active)text(344,y+6,">",theme.selected_ink,1);
        }
        rect(371,68,2,207,theme.row);
        rect(371,68+first*7,2,74,theme.accent);
        text(12,292,"Centre: select  Back: exit",dim,28);
    }else if(u->view==UI_PRACTICE||u->view==UI_SURVIVAL||u->view==UI_MULTIPLAYER){
        static const char *items[]={"Artist Quiz","Album Quiz","Name That Song","Name That Artist","Name That Album","Album Cover Quiz","Music History","Movies","TV Shows","Entertainment Mix","General Knowledge","Geography","History","Science","Sports","All Trivia","Back"};
        text(12,45,u->view==UI_SURVIVAL?"Survival: three lives":u->view==UI_MULTIPLAYER?"Two players: pass and play":"Untimed practice",dim,28);
        int first=u->practice_row>=8?(int)u->practice_row-7:0;
        for(int i=0;i<8&&first+i<QZ_KIND_COUNT+1;i++){int k=first+i;rect(10,66+i*30,355,27,k==(int)u->practice_row?sel:theme.row);text(22,72+i*30,items[k],k==(int)u->practice_row?theme.selected_ink:fg,27);}
    }else if(u->view==UI_PACKS){
        char b[64];
        if(u->pack_slot)snprintf(b,sizeof b,"Community %u%s",u->pack_slot,u->pack_slot==u->active_pack?" (active)":"");
        else snprintf(b,sizeof b,"Official%s",u->active_pack==0?" (active)":"");
        text(12,43,b,fg,28);
        if(u->pack_bytes)snprintf(b,sizeof b,"Film:%u TV:%u Other:%u",u->pack_movies,u->pack_tv,u->pack_other);
        else strcpy(b,"Empty or invalid slot");
        text(12,64,b,dim,28);
        const char *items[]={"Install / update from SD","Remove selected pack","Download official pack","Use selected pack","Next pack slot","Back"};
        for(int i=0;i<6;i++){rect(10,86+i*31,355,28,u->pack_row==(unsigned)i?sel:theme.row);text(22,92+i*31,items[i],u->pack_row==(unsigned)i?theme.selected_ink:fg,27);}
        text(12,282,u->pack_staged?"incoming.db found":"Copy incoming.db to .quiiz",dim,28);
    }else if(u->view==UI_PACK_CONFIRM){
        wrap(12,85,u->pack_action==2?"Download official pack from GitHub?":u->pack_action==1?"Remove selected pack?":u->pack_action==3?"Use selected pack for trivia?":"Validate incoming.db and replace selected slot?",fg);
        text(12,200,"Centre: confirm",fg,28);text(12,230,"Back: cancel",dim,28);
    }else if(u->view==UI_PACK_DOWNLOAD){
        char b[64];text(12,75,"Entertainment pack",fg,28);
        snprintf(b,sizeof b,"Received: %u KiB",u->download_bytes/1024);text(12,120,b,dim,28);
        text(12,165,u->download_cancel?"Cancelling...":u->download_validating?"Validating database...":"Downloading via HTTPS...",fg,28);
        text(12,270,"Back: cancel",dim,28);
    }else if(u->view==UI_PACK_WORK){
        text(12,100,"Checking local pack...",fg,28);
    }else if(u->view==UI_PACK_RESULT){
        wrap(12,85,u->message,fg);text(12,190,"Centre: Quiz Packs",dim,28);
    }else if(u->view==UI_ACHIEVEMENTS){
        qz_stats stats;char b[64];
        text(12,48,u->achievement_row?"Lifetime Statistics":"Achievements",dim,28);
        if(qz_stats_load(STATE_PATH,&stats))text(12,90,"Statistics unavailable",fg,28);
        else if(!u->achievement_row){
            static const char *names[]={"First round","Perfect round","Five in a row","100 correct answers","10 spelling answers","7 daily challenges","50 completed rounds"};
            unsigned mask=qz_achievements(&stats);
            for(unsigned i=0;i<7;i++){
                unsigned earned=mask&(1u<<i);
                rect(10,70+(int)i*29,355,26,earned?theme.good:theme.row);
                text(20,75+(int)i*29,earned?"+":"-",earned?0xffffff:dim,1);
                text(42,75+(int)i*29,names[i],earned?0xffffff:fg,26);
            }
        }else{
            snprintf(b,sizeof b,"Rounds: %u",stats.rounds);text(12,78,b,fg,28);
            snprintf(b,sizeof b,"Answers: %u",stats.answered);text(12,104,b,fg,28);
            snprintf(b,sizeof b,"Correct: %u",stats.correct);text(12,130,b,fg,28);
            snprintf(b,sizeof b,"Accuracy: %u%%",stats.answered?(unsigned)(100ULL*stats.correct/stats.answered):0);text(12,156,b,fg,28);
            snprintf(b,sizeof b,"Best streak: %u",stats.streak);text(12,182,b,fg,28);
            snprintf(b,sizeof b,"Letter answers: %u",stats.typed);text(12,208,b,fg,28);
            snprintf(b,sizeof b,"Total points: %u",stats.points);text(12,234,b,fg,28);
        }
        text(12,287,"Wheel: switch  Back: menu",dim,28);
    }else if(u->view==UI_DAILY){
        char b[64];text(12,48,"Daily Challenge",dim,28);
        if(!u->day)text(12,78,"Set the device date first.",fg,28);
        else if(u->daily_done){snprintf(b,sizeof b,"Today: %u pts / %u correct",u->daily_points,u->daily_correct);text(12,78,b,fg,28);}
        else text(12,78,"10 questions - Normal",fg,28);
        const char *items[]={u->daily_done?"Completed today":u->daily_available?"Play today's challenge":"Score storage unavailable","Practice today's quiz","Back"};
        for(int i=0;i<3;i++){rect(10,120+i*45,355,40,u->daily_row==(unsigned)i?sel:theme.row);text(22,132+i*45,items[i],u->daily_row==(unsigned)i?theme.selected_ink:fg,27);}
        text(12,275,"Play offline",dim,28);
    }else if(u->view==UI_SCORES){
        static const char *names[]={"Artist Quiz","Album Quiz","Name That Song","Name That Artist","Name That Album","Album Cover Quiz","Music History","Movies","TV Shows","Entertainment Mix","General Knowledge","Geography","History","Science","Sports","All Trivia"};
        qz_record best;char b[64];
        text(12,48,u->score_survival?"Survival Records":"High Scores",dim,28);
        text(12,80,names[u->score_row],fg,28);
        if(u->score_row>=QZ_MOVIE){snprintf(b,sizeof b,u->active_pack?"Community pack %u":"Official pack",u->active_pack);text(12,230,b,dim,28);}
        const char *levels[]={"Normal","Easy","Hard"};
        snprintf(b,sizeof b,"%s / %u questions",levels[u->difficulty],u->score_survival?20:u->round_length);text(12,110,b,dim,28);
        if(!(u->score_survival?qz_survival_load(STATE_PATH,(qz_kind)u->score_row,u->difficulty,u->variety,u->active_pack,&best):qz_record_load_slot(STATE_PATH,(qz_kind)u->score_row,u->difficulty,u->round_length,u->variety,u->active_pack,&best))){
            snprintf(b,sizeof b,"Best points: %u",best.points);text(12,155,b,fg,28);
            snprintf(b,sizeof b,"Best correct: %u",best.correct);text(12,185,b,fg,28);
            snprintf(b,sizeof b,"Rounds played: %u",best.played);text(12,215,b,fg,28);
        }else text(12,155,"Score storage unavailable",dim,28);
        text(12,265,"Centre: toggle score type",dim,28);text(12,288,"Wheel: category Back: menu",dim,28);
    }else if(u->view==UI_SETTINGS){
        char b[64];const char *difficulty[]={"Normal","Easy","Hard"};
        const char *variety[]={"Multiple choice","Mixed","More variety"};
        text(12,48,"Quiz Settings",dim,28);
        for(int i=0;i<5;i++){
            rect(10,68+i*40,355,36,u->settings_row==(unsigned)i?sel:theme.row);
            if(i==0)snprintf(b,sizeof b,"Timer: %s",difficulty[u->difficulty]);
            else if(i==1)snprintf(b,sizeof b,"Questions: %u",u->round_length);
            else if(i==2)snprintf(b,sizeof b,"%s",variety[u->variety]);
            else if(i==3)snprintf(b,sizeof b,"Game sounds: %s",u->sound?"On":"Off");
            else strcpy(b,"Done");
            text(22,78+i*40,b,u->settings_row==(unsigned)i?theme.selected_ink:fg,27);
        }
        text(12,282,"Centre: change / select",dim,28);
    }else if(u->view==UI_SYNC_CONSENT){
        text(12,55,"Sync Music Trivia",fg,28);
        text(12,90,"Connect Wi-Fi first.",dim,28);
        text(12,120,"Artist names: MusicBrainz",fg,28);
        text(12,142,"Artist IDs: Wikidata",fg,28);
        text(12,172,"No audio or file paths.",dim,28);
        text(12,210,"Up to 25 per service",dim,28);
        text(12,260,"Centre: agree and sync",fg,28);
        text(12,285,"Back: cancel",dim,28);
    }else if(u->view==UI_SYNC_RUNNING){
        char b[64];unsigned n=atomic_load(&job->completed);
        text(12,55,"Sync Music Trivia",fg,28);
        snprintf(b,sizeof b,"Progress: %u / 50",n);text(12,100,b,fg,28);
        rect(12,145,350,10,theme.row);rect(12,145,(int)(350u*n/50),10,theme.accent);
        text(12,200,atomic_load(&job->cancel)?"Cancelling...":"Downloading facts...",dim,28);
        text(12,285,"Back: cancel",dim,28);
    }else if(u->view==UI_SYNC_RESULT){
        wrap(12,85,u->message,fg);text(12,190,"Centre: main menu",dim,28);
    }else if(u->view==UI_QUESTION||u->view==UI_FEEDBACK){
        char b[64];snprintf(b,sizeof b,"Question %u / %u",u->view==UI_FEEDBACK?u->session.answered:u->session.answered+1,u->session.limit);
        text(12,42,b,dim,28);if(u->survival){snprintf(b,sizeof b,"Lives:%u",u->lives);text(267,42,b,dim,9);}else if(u->multiplayer){snprintf(b,sizeof b,"Player %u",u->player+1);text(249,42,b,dim,10);}wrap_box(12,65,u->question.prompt,fg,W-24,u->question.audio_path[0]?2:3,19);
        int art=u->question.kind==QZ_COVER;
        if(art&&cover->state==2){
            for(int y=0;y<QZ_COVER_SIZE;y++)for(int x=0;x<QZ_COVER_SIZE;x++){
                const uint8_t *rgb=cover->rgb+(y*QZ_COVER_SIZE+x)*3;
                rect(12+x,120+y,1,1,((uint32_t)rgb[0]<<16)|((uint32_t)rgb[1]<<8)|rgb[2]);
            }
        }else if(art)text(12,130,"Loading...",dim,10);
        if(u->format==QZ_BOOLEAN){
            wrap_box(12,125,u->question.choices[u->truth_choice],fg,W-24,2,17);
            for(int i=0;i<2;i++){unsigned correct=u->truth_choice==u->question.correct?0:1;uint32_t c=u->view==UI_FEEDBACK&&(unsigned)i==correct?theme.good:u->selected==(unsigned)i?sel:theme.row;rect(10,165+i*38,355,32,c);text(22,173+i*38,i?"False":"True",row_ink(c),28);}
        }else if(u->format!=QZ_MULTIPLE){
            text(12,120,u->format==QZ_SCRAMBLE?"Unscramble the answer":u->format==QZ_MISSING?"Fill missing letters":"Spell the answer",dim,28);
            if(u->format==QZ_SCRAMBLE)text(12,142,u->clue,fg,28);
            rect(10,166,355,25,theme.row);text(18,170,u->typed[0]?u->typed:"_",fg,28);
            if(u->view==UI_FEEDBACK)wrap_box(12,205,u->question.choices[u->question.correct],theme.accent,W-24,3,17);
            else{
                unsigned slots=qz_ui_key_count(u);
                for(int i=-3;i<=3;i++){
                    unsigned k=(u->keyboard+slots+i)%slots;
                    int x=12+(i+3)*50;
                    char key[8];qz_ui_key_label(u,k,key);
                    rect(x,198,47,30,i==0?sel:theme.row);
                    text(x+11,205,key,i==0?theme.selected_ink:fg,2);
                }
                if(u->format==QZ_MISSING&&u->cursor<u->typed_len)rect(18+(int)u->cursor*12,188,9,2,theme.accent);
                text(12,240,u->format==QZ_SPELL?"++: page  Back: erase":"Back: erase  Play: submit",dim,28);
            }
        }else{
        int left=art?132:10;
        for(int i=0;i<4;i++){
            uint32_t color=u->view==UI_FEEDBACK&&i==(int)u->question.correct?theme.good:
                u->view==UI_FEEDBACK&&i==(int)u->selected&&!strcmp(u->message,"Incorrect.")?theme.bad:
                i==(int)u->selected?sel:theme.row;
            rect(left,124+i*36,365-left,32,color);
            if(i==(int)u->selected)rect(left,124+i*36,3,32,theme.accent);
            char label[2]={(char)('A'+i),0};
            text(left+9,132+i*36,label,row_ink(color),1);
            wrap_box(left+30,124+i*36,u->question.choices[i],row_ink(color),365-left-34,2,16);
        }
        }
        if(u->view==UI_FEEDBACK){
            unsigned age=now_ms()-u->feedback_at;
            uint32_t c=!strcmp(u->message,"Correct!")?theme.good_ink:theme.bad_ink;
            text(12,270,u->message,c,28);
            if(u->session.streak>=3&&!strcmp(u->message,"Correct!")){char streak[24];snprintf(streak,sizeof streak,"%u in a row!",u->session.streak);text(180,270,streak,theme.fg,16);}
            if(age<450)rect(0,34,(int)(W*(450-age)/450),3,c);
        }
        else if(u->media_wait)text(12,270,"Preparing question...",dim,28);
        else if(!u->practice){
            unsigned left=u->elapsed<u->duration?u->duration-u->elapsed:0;
            rect(10,270,290,8,theme.row);
            rect(10,270,(int)(290u*left/u->duration),8,left<=5000?theme.bad_ink:theme.accent);
            snprintf(b,sizeof b,"%us",(left+999)/1000);
            text(313,266,b,fg,4);
        }else text(12,270,"Untimed practice",dim,28);
        rect(0,292,W,28,theme.header);
        unsigned shown=u->session.score;
        if(u->view==UI_FEEDBACK){unsigned age=now_ms()-u->feedback_at;if(age<450)shown=u->previous_score+(u->session.score-u->previous_score)*age/450;}
        snprintf(b,sizeof b,"Score:%u",shown);text(12,298,b,fg,15);
        snprintf(b,sizeof b,"Streak:%u",u->session.streak);text(226,298,b,theme.fg,12);
    }else if(u->view==UI_HANDOFF){
        char b[64];snprintf(b,sizeof b,"Pass to Player %u",u->player+1);text(12,90,b,fg,28);
        text(12,150,"Centre: ready",dim,28);
    }else if(u->view==UI_REVIEW){
        if(u->review_row>=u->history_count)text(12,85,"No missed answers",fg,28);
        else{
            unsigned i=u->review_row;char b[64];snprintf(b,sizeof b,"Missed question %u",i+1);text(12,43,b,dim,28);
            wrap_box(12,65,u->history[i].question.prompt,fg,W-24,3,19);
            text(12,130,"Your answer",dim,28);wrap_box(12,150,u->history[i].response,theme.bad_ink,W-24,2,17);
            text(12,192,"Correct answer",dim,28);wrap_box(12,212,u->history[i].question.choices[u->history[i].question.correct],theme.good_ink,W-24,3,17);
        }
        text(12,282,"Wheel: browse  Back: result",dim,28);
    }else if(u->view==UI_RESULT){
        char b[64];
        if(u->multiplayer){
            snprintf(b,sizeof b,"Player 1: %u pts",u->player_points[0]);text(12,55,b,fg,28);
            snprintf(b,sizeof b,"Player 2: %u pts",u->player_points[1]);text(12,80,b,fg,28);
            text(12,105,u->player_points[0]==u->player_points[1]?"Tie":u->player_points[0]>u->player_points[1]?"Player 1 wins":"Player 2 wins",theme.good_ink,28);
        }else{
            snprintf(b,sizeof b,"Correct: %u / %u",u->session.correct,u->session.answered);text(12,55,b,fg,28);
            snprintf(b,sizeof b,"Points: %u",u->session.score);text(12,80,b,fg,28);
            if(u->survival)text(12,105,u->lives?"Survival ended":"No lives remaining",dim,28);
        }
        const char *items[]={"Main menu","Review missed answers","Replay as practice"};
        for(int i=0;i<3;i++){uint32_t c=u->result_row==(unsigned)i?sel:theme.row;rect(10,145+i*40,355,35,c);text(22,154+i*40,items[i],row_ink(c),28);}
    }else{wrap(12,90,u->message,fg);text(12,190,"Centre: main menu",dim,28);}
}
static int pack_activate(qz_ui *u,unsigned slot){
    char path[256];if(qz_pack_slot_path(path,sizeof path,PACK_DIR,slot)||qz_pack_validate(path,NULL))return -1;
    if(qz_pack_slot_save(PACK_DIR,slot))return -1;
    if(setenv("QUIIZ_PACK",path,1))return -1;
    u->active_pack=slot;return 0;
}
static void pack_refresh(qz_ui *u){
    char path[256];qz_pack_info info={0};
    if(!qz_pack_slot_path(path,sizeof path,PACK_DIR,u->pack_slot))qz_pack_validate(path,&info);
    u->pack_other=info.other;u->pack_movies=info.movies;u->pack_tv=info.tv;u->pack_bytes=info.bytes;
    u->pack_staged=access(PACK_STAGE,R_OK)==0;
}
static unsigned local_day(void){
    time_t t=time(NULL);struct tm tm;
    if(!localtime_r(&t,&tm)||tm.tm_year<120||tm.tm_year>199)return 0;
    return (unsigned)(tm.tm_year+1900)*10000u+(unsigned)(tm.tm_mon+1)*100u+(unsigned)tm.tm_mday;
}
static void daily_prepare(qz_ui *u){
    qz_ui_daily_date(u,local_day());
    u->daily_kind=u->catalog?QZ_ARTIST:QZ_ENTERTAINMENT;
    qz_daily_load(STATE_PATH,u);
}
/* Opt-in diagnostics: no periodic wakeups or SD writes during gameplay.
 * Create /mnt/mmc/.quiiz/profile.enable before launching to collect one summary.
 * CPU includes reaped audio/cover children; RSS values are separate maxima,
 * not a simultaneous total. Battery drain requires an external device run. */
#include <sys/resource.h>
#include <sys/stat.h>
static struct {
    int enabled;
    unsigned start, frames, render_max, input_max, audio_starts, audio_errors, audio_launch_max;
    struct rusage self, children;
} profile;
static void profile_init(void){
    profile.enabled=access("/mnt/mmc/.quiiz/profile.enable",F_OK)==0;
    if(!profile.enabled)return;
    profile.start=now_ms();
    getrusage(RUSAGE_SELF,&profile.self);
    getrusage(RUSAGE_CHILDREN,&profile.children);
}
static unsigned long long cpu_us(const struct rusage *r){
    return (unsigned long long)r->ru_utime.tv_sec*1000000ULL+r->ru_utime.tv_usec+
           (unsigned long long)r->ru_stime.tv_sec*1000000ULL+r->ru_stime.tv_usec;
}
static void profile_finish(void){
    if(!profile.enabled)return;
    struct rusage self={0},children={0};
    if(getrusage(RUSAGE_SELF,&self)||getrusage(RUSAGE_CHILDREN,&children))return;
    FILE *out=fopen("/mnt/mmc/.quiiz/profile.log.tmp","w");
    if(!out)return;
    int n=fprintf(out,"elapsed_ms=%u\nself_cpu_us=%llu\nchild_cpu_us=%llu\nself_peak_rss_kib=%ld\nchild_peak_rss_kib=%ld\nredraws=%u\nmax_render_ms=%u\nmax_input_to_render_ms=%u\naudio_launches=%u\naudio_errors=%u\nmax_audio_request_to_launch_ms=%u\n",
        now_ms()-profile.start,cpu_us(&self)-cpu_us(&profile.self),
        cpu_us(&children)-cpu_us(&profile.children),self.ru_maxrss,children.ru_maxrss,
        profile.frames,profile.render_max,profile.input_max,profile.audio_starts,
        profile.audio_errors,profile.audio_launch_max);
    int err=fclose(out);
    if(n>=0&&!err)rename("/mnt/mmc/.quiiz/profile.log.tmp","/mnt/mmc/.quiiz/profile.log");
    else unlink("/mnt/mmc/.quiiz/profile.log.tmp");
}

int main(void){
    profile_init();theme_init();
    signal(SIGTERM,term);signal(SIGINT,term);
    int fd=open("/dev/fb0",O_RDWR|O_CLOEXEC),input=-1,rc=1;
    if(fd<0){profile_finish();return 1;}
    struct fb_var_screeninfo v;struct fb_fix_screeninfo f;void *map=MAP_FAILED;
    qz_catalog *catalog=NULL;
    qz_audio audio={0};qz_cover cover={.fd=-1};qz_sync_job job;qz_sync_job_init(&job);qz_pack_job pack_job;qz_pack_job_init(&pack_job);
    if(ioctl(fd,FBIOGET_VSCREENINFO,&v)||ioctl(fd,FBIOGET_FSCREENINFO,&f))goto done;
    if(v.xres!=H||v.yres!=W||v.xoffset||v.bits_per_pixel!=32||v.red.offset!=16||v.green.offset!=8||v.blue.offset!=0||f.line_length%4||f.line_length<H*4||((uint64_t)v.yoffset+W)*f.line_length>f.smem_len)goto done;
    map=mmap(NULL,f.smem_len,PROT_READ|PROT_WRITE,MAP_SHARED,fd,0);if(map==MAP_FAILED)goto done;
    stride=f.line_length/4;fb=(uint32_t *)map+(size_t)v.yoffset*stride;
    input=socket(AF_UNIX,SOCK_DGRAM|SOCK_CLOEXEC,0);if(input<0)goto done;
    struct sockaddr_un addr={.sun_family=AF_UNIX};strcpy(addr.sun_path,SOCK);unlink(SOCK);
    if(bind(input,(struct sockaddr *)&addr,sizeof addr))goto done;
    title_screen(1);
    qz_catalog_open(&catalog,"/mnt/data/database.db");
    qz_ui u;qz_ui_init(&u,catalog,(uint64_t)time(NULL));
    qz_settings_load(STATE_PATH,&u);
    unsigned saved_slot=qz_pack_slot_load(PACK_DIR);
    if(saved_slot){char path[256];if(!qz_pack_slot_path(path,sizeof path,PACK_DIR,saved_slot)&&!qz_pack_validate(path,NULL)&&!setenv("QUIIZ_PACK",path,1))u.active_pack=saved_slot;}
    u.pack_slot=u.active_pack;
    struct pollfd p={.fd=input,.events=POLLIN};
    int title=1;title_screen(0);
    uint64_t audio_id=0,cover_id=0;int audio_active=0,cover_active=0;unsigned cover_skips=0;unsigned tick_second=0;uint64_t tick_id=0;
    while(!stop&&!u.quit){
        qz_view previous=u.view;unsigned old_pack_slot=u.pack_slot;unsigned old_result_row=u.result_row,old_review_row=u.review_row;
        int old_audio=audio.state,old_cover=cover.state;
        unsigned old_progress=atomic_load(&job.completed),old_download=u.download_bytes;
        unsigned old_elapsed=u.elapsed;int old_sync_cancel=atomic_load(&job.cancel);
        int old_validating=u.download_validating,old_cancel=u.download_cancel;
        unsigned old_d=u.difficulty,old_n=u.round_length,old_v=u.variety,old_sound=u.sound;
        int ready=poll(&p,1,((audio.state==1||audio.state==2)||(u.view==UI_FEEDBACK&&now_ms()-u.feedback_at<500)||u.view==UI_SYNC_RUNNING||u.view==UI_PACK_DOWNLOAD||(u.view==UI_QUESTION&&(!u.practice||(u.kind==QZ_COVER&&cover.state!=2))))?100:-1);
        if(ready<0){if(errno==EINTR)continue;break;}
        unsigned input_at=profile.enabled&&ready>0?now_ms():0;
        if(ready>0){if(!(p.revents&POLLIN))break;char msg[64];ssize_t n=recv(input,msg,sizeof msg-1,0);if(n>0){msg[n]=0;if(title){int key;char extra;if(sscanf(msg,"k u %d %c",&key,&extra)==1&&msg[0]=='k'){if(key==218){title=0;}else if(key==170)u.quit=1;}}else if(!strncmp(msg,"v ",2)){int level;char arg[8],extra;if(sscanf(msg,"v %d %7s %c",&level,arg,&extra)==2)qz_audio_volume(&audio,arg);}
            else if(u.view==UI_PACK_DOWNLOAD){if(!strcmp(msg,"k u 170"))qz_pack_job_cancel(&pack_job);}
            else if(u.view==UI_SYNC_RUNNING){if(!strcmp(msg,"k u 170"))qz_sync_job_cancel(&job);}
            else if(!strcmp(msg,"k u 171")&&u.view==UI_QUESTION&&u.question.audio_path[0]){qz_audio_begin(&audio,u.question.audio_path,u.question.audio_offset,now_ms());}
            else if(!(u.view==UI_QUESTION&&u.kind==QZ_COVER&&cover.state!=2&&!strcmp(msg,"k u 218")))qz_ui_input(&u,msg,now_ms());}}
        if(!title&&!u.quit){
            unsigned now=now_ms();
            if(u.view==UI_SYNC_RUNNING){
                int start=job.running?0:qz_sync_job_start(&job);
                if(start){strcpy(u.message,start==-2?"Offline. Play local quizzes. Connect Wi-Fi to sync.":"Could not start sync.");u.view=UI_SYNC_RESULT;}
                else if(qz_sync_job_poll(&job)){
                    int result=atomic_load(&job.result);
                    if(!result)strcpy(u.message,"Sync complete. Play Music History.");
                    else if(result==1)strcpy(u.message,"Cancelled. Saved facts kept.");
                    else if(result==429||result==503)strcpy(u.message,"Service busy. Retry later.");
                    else strcpy(u.message,"Sync failed. Check Wi-Fi and clock. Saved facts kept.");
                    u.view=UI_SYNC_RESULT;
                }
            }
            qz_ui_tick(&u,now);
            if((u.view==UI_QUESTION||u.view==UI_FEEDBACK)&&u.kind==QZ_COVER){
                if(!cover_active||cover_id!=u.question.id){cover_active=1;cover_id=u.question.id;qz_cover_begin(&cover,u.question.cover_path,u.question.cover_embedded,now);}
                qz_cover_tick(&cover,now);
                if(cover.state<0){
                    if(++cover_skips<8&&u.count<QZ_MAX_ROUND){qz_ui_skip(&u,now);cover_active=0;}
                    else{strcpy(u.message,"Not enough readable covers.");u.view=UI_ERROR;}
                }else if(cover.state==2){cover_skips=0;qz_ui_media_ready(&u,now);}
            }else{if(cover_active)qz_cover_stop(&cover);cover_active=0;cover_skips=0;}
            if(u.view==UI_QUESTION&&u.question.audio_path[0]){
                if(!audio_active||audio_id!=u.question.id){
                    audio_active=1;audio_id=u.question.id;
                    qz_audio_begin(&audio,u.question.audio_path,u.question.audio_offset,now);
                }
                qz_audio_tick(&audio,now);
                if(audio.state==2||audio.state==3)qz_ui_media_ready(&u,now);
                if(audio.state<0){strcpy(u.message,"Audio unavailable. Try again.");u.view=UI_ERROR;}
            }else if(audio_active){qz_audio_stop(&audio);audio_active=0;}
            if(audio.cue!=QZ_CUE_NONE&&(audio.state==1||audio.state==2))qz_audio_tick(&audio,now);
            if(u.view==UI_QUESTION&&u.question.id!=tick_id){tick_id=u.question.id;tick_second=0;}
            if(u.view==UI_QUESTION&&previous!=UI_QUESTION){tick_id=u.question.id;tick_second=0;}
            if(u.sound&&u.view==UI_QUESTION&&!u.practice&&!u.question.audio_path[0]&&u.kind!=QZ_COVER){
                unsigned left=u.elapsed<u.duration?(u.duration-u.elapsed+999)/1000:0;
                if(left>0&&left<=3&&left!=tick_second){tick_second=left;qz_audio_cue(&audio,QZ_CUE_TICK,now);}
            }
            if(previous!=UI_FEEDBACK&&u.view==UI_FEEDBACK&&u.sound){
                if(audio.cue!=QZ_CUE_NONE)qz_audio_stop(&audio);
                qz_audio_cue(&audio,!strcmp(u.message,"Correct!")?(u.session.streak>=3&&u.session.streak%3==0?QZ_CUE_STREAK:QZ_CUE_RIGHT):QZ_CUE_WRONG,now);
            }
            if(previous!=UI_RESULT&&previous!=UI_REVIEW&&u.view==UI_RESULT&&u.sound){if(audio.cue!=QZ_CUE_NONE)qz_audio_stop(&audio);qz_audio_cue(&audio,QZ_CUE_FINISH,now);}
            if(audio.cue!=QZ_CUE_NONE&&(u.view==UI_MENU||u.view==UI_SYNC_RUNNING||!u.sound))qz_audio_stop(&audio);
            if(u.view==UI_PACK_DOWNLOAD){
                int start=pack_job.running?0:qz_pack_job_start(&pack_job);
                if(start){strcpy(u.message,start==-2?"Offline. Connect Wi-Fi to download.":"Could not start download.");u.view=UI_PACK_RESULT;}
                else if(qz_pack_job_poll(&pack_job)){
                    int result=atomic_load(&pack_job.result);
                    strcpy(u.message,result==0?"Entertainment pack installed.":result==1?"Cancelled. Existing pack kept.":result==2?"Installed pack is up to date.":result==-3?"Checksum mismatch. Existing pack kept.":result==404?"Official pack not published yet.":"Download failed. Existing pack kept.");
                    u.view=UI_PACK_RESULT;
                }else{
                    u.download_bytes=atomic_load(&pack_job.bytes);u.download_validating=atomic_load(&pack_job.validating);u.download_cancel=atomic_load(&pack_job.cancel);
                }
            }
            if(u.view==UI_PACK_WORK){
                render(&u,&cover,&job);
                char path[256];int result=qz_pack_slot_path(path,sizeof path,PACK_DIR,u.pack_slot);
                if(!result){
                    if(u.pack_action==3)result=pack_activate(&u,u.pack_slot);
                    else if(u.pack_action==1){
                        if(u.pack_slot==u.active_pack&&u.pack_slot!=0){
                            result=qz_pack_slot_save(PACK_DIR,0);
                            if(!result){unsetenv("QUIIZ_PACK");u.active_pack=0;}
                        }
                        if(!result)result=qz_pack_remove(path);
                    }else result=qz_pack_install(PACK_STAGE,path);
                }
                strcpy(u.message,result?"Pack operation failed. Check selected slot.":u.pack_action==3?"Selected pack is now active.":u.pack_action==1?"Selected pack removed.":"Pack installed. Select Use to activate.");
                u.view=UI_PACK_RESULT;
            }
            if(u.view==UI_PACKS&&(previous!=UI_PACKS||old_pack_slot!=u.pack_slot))pack_refresh(&u);
            if(old_d!=u.difficulty||old_n!=u.round_length||old_v!=u.variety||old_sound!=u.sound)qz_settings_save(STATE_PATH,&u);
            if(previous!=UI_DAILY&&u.view==UI_DAILY)daily_prepare(&u);
            if(previous!=UI_RESULT&&previous!=UI_REVIEW&&u.view==UI_RESULT){
                if(u.daily){if(qz_daily_save(STATE_PATH,&u))strcpy(u.message,"Could not save daily result.");}
                else if(u.survival)qz_survival_save(STATE_PATH,&u);
                else qz_record_save(STATE_PATH,&u);
            }
            int redraw=old_result_row!=u.result_row||old_review_row!=u.review_row||ready>0||previous!=u.view||old_audio!=audio.state||old_cover!=cover.state||
                (u.view==UI_QUESTION&&!u.practice&&u.duration&&((uint64_t)old_elapsed*290/u.duration!=(uint64_t)u.elapsed*290/u.duration||old_elapsed/1000!=u.elapsed/1000))||
                (u.view==UI_FEEDBACK&&now-u.feedback_at<600)||
                (u.view==UI_SYNC_RUNNING&&(old_progress!=atomic_load(&job.completed)||old_sync_cancel!=atomic_load(&job.cancel)))||
                (u.view==UI_PACK_DOWNLOAD&&(old_download!=u.download_bytes||old_validating!=u.download_validating||old_cancel!=u.download_cancel));
            unsigned render_at=profile.enabled&&redraw?now_ms():0;
            if(redraw)render(&u,&cover,&job);
            if(redraw&&u.view==UI_QUESTION&&u.question.audio_path[0])
                text(12,106,audio.state==1?"Preparing audio...":audio.state==2?"Playing snippet":"Play: replay snippet",theme.fg,28);
            if(profile.enabled){
                if(redraw){unsigned end=now_ms(),dt=end-render_at;profile.frames++;if(dt>profile.render_max)profile.render_max=dt;
                    if(ready>0&&end-input_at>profile.input_max)profile.input_max=end-input_at;}
                if(old_audio!=2&&audio.state==2){unsigned dt=audio.started_at-audio.requested_at;profile.audio_starts++;if(dt>profile.audio_launch_max)profile.audio_launch_max=dt;}
                if(old_audio>=0&&audio.state<0)profile.audio_errors++;
            }
        }
    }
    rc=0;
done:
    qz_pack_job_stop(&pack_job);
    qz_sync_job_stop(&job);
    qz_cover_stop(&cover);
    qz_audio_stop(&audio);
    qz_catalog_close(catalog);
    if(input>=0){close(input);unlink(SOCK);}
    if(map!=MAP_FAILED)munmap(map,f.smem_len);
    close(fd);if(font_map!=MAP_FAILED)munmap(font_map,font_len);profile_finish();return rc;
}
