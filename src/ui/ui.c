#include "q2quiz/ui.h"
#include <stdio.h>
#include <string.h>
#include <stdlib.h>
#include <ctype.h>
#include <strings.h>
#define ROUND_MS 20000u
static unsigned duration_for(const qz_ui *u,int typing){
    if(u->daily)return typing?60000u:ROUND_MS;
    if(u->difficulty==QZ_EASY)return typing?90000u:30000u;
    if(u->difficulty==QZ_HARD)return typing?45000u:12000u;
    return typing?60000u:ROUND_MS;
}
/* Fixed language pages, independent of the correct answer. */
static const unsigned page_start[]={0,0xc0,0x100,0x1ea0,0x391,0x410};
static const unsigned page_end[]={0,0xff,0x17f,0x1ef9,0x3c9,0x44f};
static unsigned lower_cp(unsigned c){
    if(c>=65&&c<=90)return c+32;
    if((c>=0xc0&&c<=0xd6)||(c>=0xd8&&c<=0xde))return c+32;
    if(c>=0x1ea0&&c<=0x1ef9)return c|1;
    if(c>=0x100&&c<=0x12f)return c|1;
    if(c>=0x132&&c<=0x137)return c|1;
    if(c>=0x139&&c<=0x148)return (c&1)?c+1:c;
    if(c>=0x14a&&c<=0x177)return c|1;
    if(c==0x178)return 0xff;
    if(c>=0x179&&c<=0x17e)return (c&1)?c+1:c;
    if(c>=0x391&&c<=0x3a1)return c+32;
    if(c>=0x3a3&&c<=0x3ab)return c+32;
    if(c>=0x410&&c<=0x42f)return c+32;
    if(c==0x401)return 0x451;
    return c;
}
static unsigned decode(const char **p){
    const unsigned char *s=(const unsigned char*)*p;unsigned c=*s++,n=0,min=0;
    if(c<128){*p=(const char*)s;return c;}
    if(c>=0xc2&&c<=0xdf){c&=31;n=1;min=128;}
    else if(c>=0xe0&&c<=0xef){c&=15;n=2;min=2048;}
    else {*p=(const char*)s;return 0xfffd;}
    while(n--){if((*s&0xc0)!=0x80){*p=(const char*)s;return 0xfffd;}c=(c<<6)|(*s++&63);}
    *p=(const char*)s;return c<min||(c>=0xd800&&c<=0xdfff)?0xfffd:c;
}
static int supported(unsigned c){
    if(c<128)return c&&strchr(QZ_KEYS,toupper((int)c))!=NULL;
    for(unsigned p=1;p<6;p++)if(c>=page_start[p]&&c<=page_end[p])return 1;
    return c==0x401||c==0x451;
}
static unsigned page_chars(unsigned page){return page?page_end[page]-page_start[page]+1+(page==5?2:0):(unsigned)strlen(QZ_KEYS);}
unsigned qz_ui_key_count(const qz_ui *u){return page_chars(u->keyboard_page)+1+(u->format==QZ_SPELL?1:0);}
void qz_ui_key_label(const qz_ui *u,unsigned key,char out[8]){
    unsigned n=page_chars(u->keyboard_page),cp;
    out[0]=0;
    if(key==n){strcpy(out,"OK");return;}
    if(key==n+1&&u->format==QZ_SPELL){strcpy(out,"++");return;}
    if(key>=n)return;
    cp=u->keyboard_page?(u->keyboard_page==5&&key>=64?(key==64?0x401:0x451):page_start[u->keyboard_page]+key):(unsigned char)QZ_KEYS[key];
    if(cp==' '){strcpy(out,"SP");return;}
    if(cp<128){out[0]=(char)cp;out[1]=0;}
    else if(cp<2048){out[0]=(char)(0xc0|(cp>>6));out[1]=(char)(0x80|(cp&63));out[2]=0;}
    else{out[0]=(char)(0xe0|(cp>>12));out[1]=(char)(0x80|((cp>>6)&63));out[2]=(char)(0x80|(cp&63));out[3]=0;}
}
static int equal_text(const char *a,const char *b){
    while(*a&&*b)if(lower_cp(decode(&a))!=lower_cp(decode(&b)))return 0;
    return !*a&&!*b;
}
static unsigned text_chars(const char *s){unsigned n=0;while(*s){decode(&s);n++;}return n;}
static int spellable(const char *s){
    unsigned n=0,letters=0;
    while(*s){unsigned c=decode(&s);if(!supported(c)||++n>24)return 0;if(c>=128||isalpha((int)c))letters++;}
    return n>=2&&letters>=2;
}
void qz_ui_format(qz_ui *u,qz_format format){
    const char *answer=u->question.choices[u->question.correct];
    u->format=QZ_MULTIPLE;u->duration=duration_for(u,0);u->keyboard=0;u->keyboard_page=0;u->typed_len=0;u->cursor=0;
    u->typed[0]=u->clue[0]=0;u->truth_choice=0;
    if(format==QZ_MULTIPLE||u->kind==QZ_COVER||u->question.audio_path[0])return;
    if(format==QZ_BOOLEAN){
        if(!*answer)return;
        u->format=format;u->truth_choice=u->question.correct;
        if(qz_random(&u->rng,2)){unsigned offset=1+qz_random(&u->rng,3);u->truth_choice=(u->question.correct+offset)%4;}return;
    }
    if(!spellable(answer))return;
    for(const unsigned char *p=(const unsigned char*)answer;*p;p++)if(*p>=128){format=QZ_SPELL;break;}
    u->format=format;u->duration=duration_for(u,1);
    if(format==QZ_MISSING){
        size_t n=strlen(answer);
        unsigned hidden=0;
        for(size_t i=0;i<n;i++){
            unsigned char c=(unsigned char)answer[i];
            u->clue[i]=(char)(isalpha(c)&&i%3==1?'_':toupper(c));
            if(u->clue[i]=='_')hidden++;
        }
        if(!hidden){u->format=QZ_SPELL;u->clue[0]=0;}
        else{u->clue[n]=0;strcpy(u->typed,u->clue);u->typed_len=(unsigned)n;while(u->typed[u->cursor]!='_')u->cursor++;}
    }else if(format==QZ_SCRAMBLE){
        size_t n=strlen(answer);
        for(size_t i=0;i<n;i++)u->clue[i]=(char)toupper((unsigned char)answer[i]);
        u->clue[n]=0;
        for(size_t i=n-1;i>0;i--){unsigned j=qz_random(&u->rng,(unsigned)i+1);char c=u->clue[i];u->clue[i]=u->clue[j];u->clue[j]=c;}
        if(!strcasecmp(u->clue,answer)){u->format=QZ_SPELL;u->clue[0]=0;}
    }
}
int qz_ui_hidden_choices(const qz_ui *u){
    return u->view==UI_QUESTION&&u->format==QZ_MULTIPLE&&(u->question.kind==QZ_TITLE||u->question.kind==QZ_AUDIO_ARTIST||u->question.kind==QZ_AUDIO_ALBUM)&&u->question.audio_path[0];
}
/* Keep the first letter or digit of each of the first QZ_HINT_LETTERS words and every space or punctuation
 * mark; every later letter or digit becomes '_' (one per character, UTF-8 aware). */
void qz_ui_hint(const char *in,char *out,size_t size){
    size_t o=0;int first=1,shown=0;
    if(!size)return;
    while(*in&&o+1<size){
        const char *start=in;unsigned c=decode(&in);size_t n=(size_t)(in-start);
        int word=c>=128?c!=0xfffd:isalnum((int)c);
        if(c==' '){first=1;}
        else if(word&&(!first||shown>=QZ_HINT_LETTERS)){first=0;out[o++]='_';continue;}
        else if(word){first=0;shown++;}
        if(o+n>=size)break;
        memcpy(out+o,start,n);o+=n;
    }
    out[o]=0;
}
static void grade(qz_ui *u,unsigned now,int timeout){
    unsigned elapsed=now-u->started,choice=4;
    if(!timeout){
        if(u->format==QZ_MULTIPLE)choice=u->selected;
        else if(u->format==QZ_BOOLEAN){
            if((u->selected==0)==(u->truth_choice==u->question.correct))choice=u->question.correct;
        }else if(equal_text(u->typed,u->question.choices[u->question.correct]))choice=u->question.correct;
    }
    u->previous_score=u->session.score;u->feedback_at=now;
    unsigned prior_correct=u->session.correct;
    qz_answer(&u->session,&u->question,choice,elapsed,u->duration);
    if(u->survival&&u->session.correct==prior_correct&&u->lives)u->lives--;
    if(u->multiplayer){u->player_points[u->player]+=u->session.score-u->previous_score;u->player_correct[u->player]+=u->session.correct-prior_correct;u->session.streak=0;}
    if(!u->replay&&u->count&&u->count<=QZ_MAX_ROUND){
        unsigned i=(unsigned)u->count-1;u->history[i].answered=1;u->history[i].correct=u->session.correct>prior_correct;
        snprintf(u->history[i].response,sizeof u->history[i].response,"%s",timeout?"Timed out":u->format==QZ_MULTIPLE?u->question.choices[u->selected]:u->format==QZ_BOOLEAN?(u->selected?"False":"True"):u->typed);
    }
    if(u->session.streak>u->peak_streak)u->peak_streak=u->session.streak;
    if(choice==u->question.correct&&!timeout&&u->format>=QZ_SPELL&&u->format<=QZ_SCRAMBLE)u->typed_correct++;
    strcpy(u->message,timeout?"Time is up!":choice==u->question.correct?"Correct!":"Incorrect.");
    u->view=UI_FEEDBACK;
}
static void type_key(qz_ui *u,unsigned now){
    unsigned keys=page_chars(u->keyboard_page);
    if(u->keyboard==keys){grade(u,now,0);return;}
    if(u->format==QZ_SPELL&&u->keyboard==keys+1){u->keyboard_page=(u->keyboard_page+1)%6;u->keyboard=0;return;}
    char key[8];qz_ui_key_label(u,u->keyboard,key);
    char c=u->keyboard_page?0:QZ_KEYS[u->keyboard];
    if(u->format==QZ_MISSING){
        if(u->cursor>=u->typed_len)return;
        u->typed[u->cursor++]=c;
        while(u->cursor<u->typed_len&&u->clue[u->cursor]!='_')u->cursor++;
        if(u->cursor==u->typed_len)u->keyboard=keys;
    }else if(text_chars(u->typed)<24){
        if(!u->keyboard_page&&c==' ')strcpy(key," ");
        size_t n=strlen(key);if(u->typed_len+n<sizeof u->typed){memcpy(u->typed+u->typed_len,key,n+1);u->typed_len+=(unsigned)n;}
    }
}
static int erase(qz_ui *u){
    if(u->format==QZ_MISSING){
        unsigned p=u->cursor;
        while(p){p--;if(u->clue[p]=='_'){u->typed[p]='_';u->cursor=p;return 1;}}
        return 0;
    }
    if(!u->typed_len)return 0;
    do {u->typed_len--;} while(u->typed_len&&((unsigned char)u->typed[u->typed_len]&0xc0)==0x80);
    u->typed[u->typed_len]=0;return 1;
}
/* Quick Play pool: music first in spirit, then every trivia category. */
static const qz_kind mix_kinds[]={QZ_TITLE,QZ_ARTIST,QZ_AUDIO_ARTIST,QZ_ALBUM,QZ_AUDIO_ALBUM,QZ_COVER,QZ_FACT,QZ_MOVIE,QZ_TV,QZ_GENERAL,QZ_GEOGRAPHY,QZ_HISTORY,QZ_SCIENCE,QZ_SPORTS};
#define MIX_COUNT (sizeof mix_kinds/sizeof mix_kinds[0])
static qz_status mix_question(qz_ui *u){
    qz_status s=QZ_EMPTY;
    /* One-in-twenty opportunity for the built-in bank, with no adjacent
     * Music Trivia when other categories are available. The normal fact
     * category uses synced facts only, avoiding a second built-in lottery. */
    if(u->mix_last!=QZ_FACT&&qz_random(&u->rng,20)==0){
        s=qz_builtin_music_question(&u->rng,u->ids,u->seen_count,&u->question);
        if(s==QZ_OK){u->kind=u->mix_last=QZ_FACT;return s;}
    }
    for(;;){
        unsigned avail[MIX_COUNT],n=0;
        for(unsigned i=0;i<MIX_COUNT;i++)if(!(u->mix_off&(1u<<i))&&mix_kinds[i]!=u->mix_last)avail[n++]=i;
        if(!n)for(unsigned i=0;i<MIX_COUNT;i++)if(!(u->mix_off&(1u<<i)))avail[n++]=i;
        if(!n){
            s=qz_builtin_music_question(&u->rng,u->ids,u->seen_count,&u->question);
            if(s==QZ_OK)u->kind=u->mix_last=QZ_FACT;
            return s;
        }
        unsigned pick=avail[qz_random(&u->rng,n)];
        s=mix_kinds[pick]==QZ_FACT?qz_synced_music_question(&u->rng,u->ids,u->seen_count,&u->question):qz_catalog_question(u->catalog,&u->rng,mix_kinds[pick],u->ids,u->seen_count,&u->question);
        if(s==QZ_OK){u->kind=mix_kinds[pick];u->mix_last=u->kind;return s;}
        if(s==QZ_BUSY)return s;
        u->mix_off|=1u<<pick;
    }
}
static void reset_round(qz_ui *u){u->count=0;u->seen_count=0;u->history_count=0;u->replay=0;u->replay_pos=0;u->result_row=0;u->review_row=0;u->player=0;memset(u->player_points,0,sizeof u->player_points);memset(u->player_correct,0,sizeof u->player_correct);}
static void next(qz_ui *u,unsigned now){
    if(u->replay){
        while(u->replay_pos<u->history_count&&!u->history[u->replay_pos].answered)u->replay_pos++;
        if(u->replay_pos>=u->history_count){u->result_row=0;u->view=UI_RESULT;return;}
        u->question=u->history[u->replay_pos++].question;if(u->mix&&u->question.kind<QZ_KIND_COUNT)u->kind=u->question.kind;u->count++;u->selected=0;u->elapsed=0;u->started=now;u->view=UI_QUESTION;u->media_wait=u->question.audio_path[0]!=0||u->kind==QZ_COVER;qz_ui_format(u,QZ_MULTIPLE);return;
    }
    if((u->survival&&!u->lives)||u->count>=QZ_MAX_ROUND||u->session.answered>=u->session.limit){u->view=UI_RESULT;return;}
    qz_status s=u->mix?mix_question(u):u->daily&&u->kind==QZ_FACT?qz_builtin_music_question(&u->rng,u->ids,u->seen_count,&u->question):qz_catalog_question(u->catalog,&u->rng,u->kind,u->ids,u->seen_count,&u->question);
    if(s!=QZ_OK){
        if((s==QZ_EMPTY||s==QZ_UNAVAILABLE||u->mix)&&s!=QZ_BUSY&&u->session.answered){u->view=UI_RESULT;return;}
        snprintf(u->message,sizeof u->message,"%s",s==QZ_BUSY?"Library busy. Try again.":u->mix?"No questions available. Add music or install a trivia pack.":u->kind==QZ_FACT?"No more eligible music trivia questions.":u->kind>=QZ_MOVIE?"No eligible local trivia pack. Install entertainment.db.":"Not enough eligible songs.");
        u->view=UI_ERROR;return;
    }
    u->history[u->count].question=u->question;u->history[u->count].answered=0;u->history[u->count].correct=0;u->history[u->count].response[0]=0;
    u->ids[u->seen_count++]=u->question.id;u->count++;u->history_count=(unsigned)u->count;u->selected=0;u->elapsed=0;u->started=now;u->view=UI_QUESTION;u->media_wait=u->question.audio_path[0]!=0||u->kind==QZ_COVER;
    unsigned interval=u->daily?5:u->variety==2?2:u->variety==1?5:0;
    qz_ui_format(u,interval&&u->count%interval==0?(qz_format)(1+qz_random(&u->rng,4)):QZ_MULTIPLE);
}
void qz_ui_daily_date(qz_ui *u,unsigned day){
    if(u->day!=day){u->day=day;u->daily_done=0;u->daily_points=0;u->daily_correct=0;}
}
static void start_daily(qz_ui *u,unsigned now,int practice){
    if(!u->day||(!practice&&(!u->daily_available||u->daily_done)))return;
    u->survival=0;u->multiplayer=0;u->mix=0;u->daily=1;u->practice=practice;u->kind=u->daily_kind;
    u->rng.state=UINT64_C(0x515549495a000001)^((uint64_t)u->day*UINT64_C(0x9e3779b97f4a7c15));
    qz_session_init(&u->session,10,practice);reset_round(u);u->peak_streak=0;u->typed_correct=0;next(u,now);
}
void qz_ui_skip(qz_ui *u,unsigned now){
    if(u->view!=UI_QUESTION)return;
    /* A media failure is not an answer: keep the ID excluded, but reclaim the
     * question slot so the player can still complete the full round. */
    if(u->count)u->count--;
    if(!u->replay){
        u->history_count=(unsigned)u->count;
        if(u->seen_count-u->count>=QZ_MAX_SKIPS){
            if(u->session.answered)u->view=UI_RESULT;
            else{strcpy(u->message,"No playable questions found.");u->view=UI_ERROR;}
            return;
        }
    }
    next(u,now);
}
void qz_ui_init(qz_ui *u,qz_catalog *catalog,uint64_t seed){
    memset(u,0,sizeof *u);u->catalog=catalog;u->rng.state=seed;u->round_length=10;u->variety=1;u->sound=1;
}
static void confirm(qz_ui *u,unsigned now){
    if(u->view==UI_HOME){
        if(u->home_row==1){u->mix=0;u->multiplayer=0;u->view=UI_MENU;return;}
        if(u->home_row==2){u->mix=0;u->practice_row=0;u->view=UI_MULTIPLAYER;return;}
        if(u->home_row==3){u->settings_row=0;u->view=UI_SETTINGS;return;}
        if(u->home_row==4){u->quit=1;return;}
        u->survival=0;u->multiplayer=0;u->daily=0;u->practice=0;u->mix=1;u->mix_off=0;u->mix_last=QZ_KIND_COUNT;
        qz_session_init(&u->session,u->round_length,0);reset_round(u);u->peak_streak=0;u->typed_correct=0;next(u,now);
    }else if(u->view==UI_MENU){
        u->mix=0;
        if(u->menu==22){u->practice_row=0;u->view=UI_SURVIVAL;return;}
        if(u->menu==15){u->pack_row=0;u->view=UI_PACKS;return;}
        if(u->menu==14){u->achievement_row=0;u->view=UI_ACHIEVEMENTS;return;}
        if(u->menu==13){u->daily_row=0;u->view=UI_DAILY;return;}
        if(u->menu==12){u->score_survival=0;u->score_row=0;u->view=UI_SCORES;return;}
        if(u->menu==8){u->view=UI_SYNC_CONSENT;return;}
        if(u->menu==2){u->practice_row=0;u->view=UI_PRACTICE;return;}
        if(!u->catalog&&u->menu<7){strcpy(u->message,"Music library unavailable.");u->view=UI_ERROR;return;}
        u->survival=0;u->multiplayer=0;u->daily=0;u->practice=0;u->kind=u->menu>=16?(qz_kind)(QZ_GENERAL+u->menu-16):u->menu==9?QZ_MOVIE:u->menu==10?QZ_TV:u->menu==11?QZ_ENTERTAINMENT:u->menu==7?QZ_FACT:u->menu==6?QZ_COVER:u->menu==3?QZ_TITLE:u->menu==4?QZ_AUDIO_ARTIST:u->menu==5?QZ_AUDIO_ALBUM:u->menu==1?QZ_ALBUM:QZ_ARTIST;
        qz_session_init(&u->session,u->round_length,u->practice);reset_round(u);u->peak_streak=0;u->typed_correct=0;next(u,now);
    }else if(u->view==UI_PRACTICE||u->view==UI_SURVIVAL||u->view==UI_MULTIPLAYER){
        if(u->practice_row>=QZ_KIND_COUNT){u->view=u->view==UI_MULTIPLAYER?UI_HOME:UI_MENU;return;}
        u->multiplayer=u->view==UI_MULTIPLAYER;u->survival=u->view==UI_SURVIVAL;u->lives=u->survival?3:0;u->mix=0;
        u->daily=0;u->practice=!u->survival&&!u->multiplayer;u->kind=(qz_kind)u->practice_row;
        if(!u->catalog&&u->kind<QZ_FACT){strcpy(u->message,"Music library unavailable.");u->view=UI_ERROR;return;}
        qz_session_init(&u->session,u->survival?QZ_MAX_ROUND:u->multiplayer?10:u->round_length,u->practice);reset_round(u);u->peak_streak=0;u->typed_correct=0;if(u->multiplayer)u->view=UI_HANDOFF;else next(u,now);
    }else if(u->view==UI_SCORES){if(u->score_row)u->score_survival=!u->score_survival;
    }else if(u->view==UI_PACKS){
        if(u->pack_row==5)u->view=UI_MENU;
        else if(u->pack_row==4){u->pack_slot=(u->pack_slot+1)%5;}
        else if(u->pack_row==2&&u->pack_slot!=0){strcpy(u->message,"Online download is for official slot only.");u->view=UI_PACK_RESULT;}
        else{u->pack_action=(int)u->pack_row;u->view=UI_PACK_CONFIRM;}
    }else if(u->view==UI_PACK_CONFIRM){u->view=u->pack_action==2?UI_PACK_DOWNLOAD:UI_PACK_WORK;
    }else if(u->view==UI_PACK_DOWNLOAD){return;
    }else if(u->view==UI_PACK_WORK){return;
    }else if(u->view==UI_PACK_RESULT){u->view=UI_PACKS;
    }else if(u->view==UI_DAILY){
        if(u->daily_row==2)u->view=UI_MENU;
        else start_daily(u,now,u->daily_row==1);
    }else if(u->view==UI_SETTINGS){
        if(u->settings_row==0)u->difficulty=(qz_difficulty)((u->difficulty+1)%3);
        else if(u->settings_row==1)u->round_length=u->round_length==5?10:u->round_length==10?20:5;
        else if(u->settings_row==2)u->variety=(u->variety+1)%3;
        else if(u->settings_row==3)u->sound=!u->sound;
        else if(u->settings_row==4)u->soundtrack=!u->soundtrack;
        else if(u->settings_row==5){u->about_page=0;u->view=UI_ABOUT;}
        else u->view=UI_HOME;
    }else if(u->view==UI_SYNC_CONSENT){u->view=UI_SYNC_RUNNING;
    }else if(u->view==UI_SYNC_RUNNING){return;
    }else if(u->view==UI_QUESTION){
        if(u->media_wait)return;
        if(u->format==QZ_MULTIPLE||u->format==QZ_BOOLEAN)grade(u,now,0);
        else type_key(u,now);
    }else if(u->view==UI_HANDOFF){next(u,now);
    }else if(u->view==UI_FEEDBACK){
        if(u->multiplayer&&u->session.answered<u->session.limit&&u->count<QZ_MAX_ROUND){u->player^=1;u->view=UI_HANDOFF;}else next(u,now);
    }else if(u->view==UI_RESULT){
        if(u->result_row==1){u->review_row=0;while(u->review_row<u->history_count&&(!u->history[u->review_row].answered||u->history[u->review_row].correct))u->review_row++;u->view=UI_REVIEW;}
        else if(u->result_row==2&&u->history_count){unsigned n=0;for(unsigned i=0;i<u->history_count;i++)n+=!!u->history[i].answered;if(n){u->replay=1;u->replay_pos=0;u->count=0;u->daily=u->survival=u->multiplayer=0;u->practice=1;qz_session_init(&u->session,n,1);next(u,now);}}
        else u->view=(u->mix||u->home_row==2)?UI_HOME:UI_MENU;
    }else if(u->view==UI_REVIEW){u->view=UI_RESULT;
    }else if(u->view==UI_ABOUT){u->about_page^=1;}
    else u->view=(u->mix||u->home_row==2)?UI_HOME:UI_MENU;
}
void qz_ui_media_ready(qz_ui *u,unsigned now){if(u->view==UI_QUESTION&&u->media_wait){u->media_wait=0;u->started=now;u->elapsed=0;}}
void qz_ui_tick(qz_ui *u,unsigned now){
    if(u->view==UI_QUESTION&&!u->media_wait){u->elapsed=now-u->started;if(!u->practice&&u->elapsed>=u->duration)grade(u,now,1);}
}
void qz_ui_input(qz_ui *u,const char *m,unsigned now){
    int n; char extra;
    if(!m)return;
    qz_view before=u->view;qz_ui_tick(u,now);
    if(before==UI_QUESTION&&u->view==UI_FEEDBACK)return;
    if(sscanf(m,"w %d %c",&n,&extra)==1&&m[0]=='w'&&n>=-2000&&n<=2000){
        if(u->view!=UI_HOME&&u->view!=UI_ABOUT&&u->view!=UI_MENU&&u->view!=UI_QUESTION&&u->view!=UI_SETTINGS&&u->view!=UI_SCORES&&u->view!=UI_DAILY&&u->view!=UI_ACHIEVEMENTS&&u->view!=UI_PACKS&&u->view!=UI_PRACTICE&&u->view!=UI_SURVIVAL&&u->view!=UI_MULTIPLAYER&&u->view!=UI_RESULT&&u->view!=UI_REVIEW)return;
        u->wheel-=n;
        unsigned *sel=u->view==UI_MENU?&u->menu:&u->selected;
        unsigned nsel=u->view==UI_MENU?QZ_MENU_COUNT:u->format==QZ_BOOLEAN?2:4;
        if(u->view==UI_RESULT){sel=&u->result_row;nsel=3;}
        if(u->view==UI_HOME){sel=&u->home_row;nsel=QZ_HOME_COUNT;}
        if(u->view==UI_ABOUT){sel=&u->about_page;nsel=2;}
        if(u->view==UI_REVIEW){if(!n||u->review_row>=u->history_count)return;int dir=n<0?1:-1;int i=(int)u->review_row;for(int j=0;j<(int)u->history_count;j++){i=(i+dir+(int)u->history_count)%(int)u->history_count;if(u->history[i].answered&&!u->history[i].correct){u->review_row=(unsigned)i;break;}}u->wheel=0;return;}
        if(u->view==UI_SETTINGS){sel=&u->settings_row;nsel=QZ_SETTINGS_COUNT;}
        if(u->view==UI_SCORES){sel=&u->score_row;nsel=QZ_KIND_COUNT+1;}
        if(u->view==UI_DAILY){sel=&u->daily_row;nsel=3;}
        if(u->view==UI_PRACTICE||u->view==UI_SURVIVAL||u->view==UI_MULTIPLAYER){sel=&u->practice_row;nsel=QZ_KIND_COUNT+1;}
        if(u->view==UI_PACKS){sel=&u->pack_row;nsel=6;}
        if(u->view==UI_ACHIEVEMENTS){sel=&u->achievement_row;nsel=2;}
        if(u->view==UI_QUESTION&&u->format>=QZ_SPELL&&u->format<=QZ_SCRAMBLE){sel=&u->keyboard;nsel=qz_ui_key_count(u);}
        while(u->wheel>=50){*sel=(*sel+1)%nsel;u->wheel-=50;}
        while(u->wheel<=-50){*sel=(*sel+nsel-1)%nsel;u->wheel+=50;}
    }else if(sscanf(m,"k u %d %c",&n,&extra)==1&&m[0]=='k'){
        if(n==218)confirm(u,now);
        if(n==171&&u->view==UI_QUESTION&&u->format>=QZ_SPELL&&u->format<=QZ_SCRAMBLE)grade(u,now,0);
        if(n==170){if(u->view==UI_ABOUT){u->view=UI_SETTINGS;u->wheel=0;return;}if(u->view==UI_SETTINGS){u->view=UI_HOME;u->wheel=0;return;}if(u->view==UI_REVIEW){u->view=UI_RESULT;return;}if(u->view==UI_PACK_CONFIRM||u->view==UI_PACK_RESULT){u->view=UI_PACKS;return;}if(u->view==UI_QUESTION&&u->format>=QZ_SPELL&&u->format<=QZ_SCRAMBLE&&erase(u))return;if(u->view==UI_HOME)u->quit=1;else u->view=u->view==UI_MENU||u->view==UI_MULTIPLAYER||u->mix||u->home_row==2?UI_HOME:UI_MENU;u->wheel=0;}
    }
}
