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
#define Q2_APP_ID "quiiz"
#include "q2_app_dir.h"   /* .quiiz, or .q2/apps/quiiz on Q2 Pod 2.x */
#define PACK_DIR q2_app_dir()
#define PACK_STAGE q2_app_path("incoming.db")
#define STATE_PATH q2_app_path("state.db")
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
#include <math.h>
#include <stdlib.h>
#include "glyphs.h"
#include "title.h"
#include "uifont.h"
#ifndef QZ_VERSION
#define QZ_VERSION "dev"
#endif
#define SOCK "/tmp/q2-quiiz.input.sock"
#define W 375
#define H 320
static volatile sig_atomic_t stop;
static void term(int sig){(void)sig;stop=1;}
static unsigned now_ms(void){struct timespec t;clock_gettime(CLOCK_MONOTONIC,&t);return (unsigned)t.tv_sec*1000u+(unsigned)t.tv_nsec/1000000u;}
static uint32_t *fb;
static unsigned stride;
/* Everything is drawn into a cached back buffer laid out like the panel
 * (column-major, 320 px per column) and copied to /dev/fb0 in one pass, so
 * blending reads cheap RAM instead of the uncached framebuffer and a frame
 * never shows half-drawn. */
static uint32_t backbuf[W*H],bgbuf[W*H];
static uint32_t *screen_map;
static unsigned screen_stride;
static int screen_fd=-1,screen_back=-1,screen_original;
static struct fb_var_screeninfo screen_var;
#define PX(x,y) fb[(size_t)(x)*stride+(H-1-(y))]
/* Like q2-n64/Pocket Boy/Q2-PSXEmu: the X2000 display controller reads the
 * top byte as alpha (0 shows black), so every pixel gets 0xff there; and the
 * frame is written to the hidden page, then shown with FBIOPAN_DISPLAY.
 * Without a second page it falls back to drawing on the shown one. */
static void present(void){
    if(!screen_map)return;
    int page=screen_back>=0?screen_back:screen_original;
    uint32_t *dst=screen_map+(size_t)page*screen_stride;
    for(int x=0;x<W;x++){
        uint32_t *d=dst+(size_t)x*screen_stride;const uint32_t *src=fb+(size_t)x*stride;
        for(int y=0;y<H;y++)d[y]=src[y]|0xff000000u;
    }
    if(screen_back<0)return;
    screen_var.yoffset=(unsigned)screen_back;
    if(!ioctl(screen_fd,FBIOPAN_DISPLAY,&screen_var)){screen_back=screen_back?0:W;return;}
    screen_back=-1;  /* No page flips here: draw on the shown page from now on. */
    present();
}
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
/* t is 0..256 */
static uint32_t lerp(uint32_t a,uint32_t b,unsigned t){
    uint32_t rb=((a&0xff00ff)*(256-t)+(b&0xff00ff)*t)>>8&0xff00ff;
    uint32_t g=((a&0x00ff00)*(256-t)+(b&0x00ff00)*t)>>8&0x00ff00;
    return rb|g;
}
static void blend_rect(int x,int y,int w,int h,uint32_t c,unsigned a){
    int right=x+w<W?x+w:W,bottom=y+h<H?y+h:H;
    if(x<0)x=0;
    if(y<0)y=0;
    for(int i=x;i<right;i++)for(int j=y;j<bottom;j++)PX(i,j)=lerp(PX(i,j),c,a);
}
/* Coverage (0..256) of pixel (px,py) by a circle centred at (cx,cy),
 * 4x4 supersampled near the edge. */
static unsigned circle_cover(int px,int py,float cx,float cy,float r){
    float dx=(float)px+0.5f-cx,dy=(float)py+0.5f-cy,d2=dx*dx+dy*dy;
    float in=r-0.75f,out=r+0.75f;
    if(in>0&&d2<=in*in)return 256;
    if(d2>=out*out)return 0;
    unsigned n=0;
    for(int j=0;j<4;j++)for(int i=0;i<4;i++){
        float sx=(float)px+0.125f+0.25f*(float)i-cx,sy=(float)py+0.125f+0.25f*(float)j-cy;
        n+=sx*sx+sy*sy<=r*r;
    }
    return n*16;
}
/* Rounded box with a vertical gradient and anti-aliased corners; a<256 blends
 * over what is there. */
static void rbox(int x,int y,int w,int h,int r,uint32_t top,uint32_t bot,unsigned a){
    if(w<=0||h<=0)return;
    if(r*2>h)r=h/2;
    if(r*2>w)r=w/2;
    float fr=(float)r;
    for(int row=0;row<h;row++){
        int yy=y+row;
        if(yy<0||yy>=H)continue;
        uint32_t c=h>1?lerp(top,bot,(unsigned)(row*256/(h-1))):top;
        int corner=r&&(row<r||row>=h-r);
        float cy=row<r?(float)(y+r):(float)(y+h-r);
        for(int col=0;col<w;col++){
            int xx=x+col;
            if(xx<0||xx>=W)continue;
            unsigned cov=256;
            if(corner&&(col<r||col>=w-r))cov=circle_cover(xx,yy,col<r?(float)(x+r):(float)(x+w-r),cy,fr);
            if(!cov)continue;
            unsigned aa=a>=256?cov:a*cov>>8;
            PX(xx,yy)=aa>=256?c:lerp(PX(xx,yy),c,aa);
        }
    }
}
/* Anti-aliased filled circle with a vertical gradient. */
static void disc(int cx,int cy,int r,uint32_t top,uint32_t bot){
    float fx=(float)cx+0.5f,fy=(float)cy+0.5f,fr=(float)r+0.5f;
    for(int yy=cy-r-1;yy<=cy+r+1;yy++){
        if(yy<0||yy>=H)continue;
        uint32_t c=lerp(top,bot,(unsigned)((yy-cy+r+1)*256/(2*r+3)));
        for(int xx=cx-r-1;xx<=cx+r+1;xx++){
            if(xx<0||xx>=W)continue;
            unsigned cov=circle_cover(xx,yy,fx,fy,fr);
            if(cov)PX(xx,yy)=cov>=256?c:lerp(PX(xx,yy),c,cov);
        }
    }
}
/* Soft drop shadow and an optional glow ring around a box. */
static void shadow(int x,int y,int w,int h,int r){rbox(x+1,y+3,w,h,r,0x050012,0x050012,110);}
static void glow(int x,int y,int w,int h,int r,uint32_t c){
    rbox(x-4,y-4,w+8,h+8,r+4,c,c,40);
    rbox(x-2,y-2,w+4,h+4,r+2,c,c,70);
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
static int fallback_glyph(int x,int y,unsigned cp,uint32_t color,int s){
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
    for(int j=0;j<16;j++)for(int i=0;i<16;i++){
        unsigned a=font_cache[slot].pixels[j*16+i];
        if(a)blend_rect(x+i*s,y+j*s,s,s,color,a+(a>>7));
    }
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
/* ASCII uses the anti-aliased proportional DejaVu Sans faces from
 * tools/uifont.py (regular/bold, plus a large bold face for scale 2); other
 * scripts keep the 8x16 bitmap font and the firmware font fallback. */
static int glyph_width_fx(unsigned ch,int scale,int bold){
    if(scale==2&&ch>=32&&ch<127)return ui_big_advance[ch-32];
    int gi=builtin_index(ch);
    if(gi>=0&&ui_advance[bold?1:0][gi])return ui_advance[bold?1:0][gi]*scale;
    return (gi>=0?9:16)*scale;
}
/* Blend a 4-bit coverage cell (two pixels per byte) at an integer scale. */
static void aa_cell(int x,int y,const unsigned char *cell,int cw,int ch,uint32_t c,int scale){
    for(int row=0;row<ch;row++){
        int yy=y+row*scale;
        if(yy+scale<=0||yy>=H)continue;
        for(int col=0;col<cw;col++){
            unsigned v=cell[row*(cw/2)+col/2];
            unsigned a=(col&1?v>>4:v&15)*17;
            if(!a)continue;
            a+=a>>7;
            for(int dx=0;dx<scale;dx++)for(int dy=0;dy<scale;dy++){
                int px=x+col*scale+dx,py=yy+dy;
                if(px>=0&&px<W&&py>=0&&py<H)PX(px,py)=lerp(PX(px,py),c,a);
            }
        }
    }
}
/* Text at scale 1 (16 px line) or 2 (32 px line); returns the x just past
 * the last glyph drawn. Everything is anti-aliased: DejaVu Sans coverage for
 * the scripts it has, the firmware font's own coverage beyond that. */
static int text_s(int x,int y,const char *s,uint32_t c,int max,int scale,int bold){
    for(int i=0;*s&&i<max;i++){
        unsigned ch=utf8_next(&s);
        int width=glyph_width_fx(ch,scale,bold);
        if(x+width>W)break;
        if(scale==2&&ch>=32&&ch<127){aa_cell(x-1,y,ui_big[ch-32],32,32,c,1);x+=width;continue;}
        int gi=builtin_index(ch),face=bold?1:0;
        if(gi>=0&&ui_advance[face][gi]){aa_cell(x-scale,y-2*scale,ui_font[face][gi],16,18,c,scale);x+=width;continue;}
        if(gi<0&&fallback_glyph(x,y,ch,c,scale)){if(bold)fallback_glyph(x+1,y,ch,c,scale);x+=width;continue;}
        if(gi<0)gi='?'-32;
        for(int row=0;row<16;row++)for(int col=0;col<8;col++)
            if(glyphs[gi][row]&(1u<<col))blend_rect(x+col*scale,y+row*scale,scale+(bold?1:0),scale,c,200);
        x+=width;
    }
    return x;
}
static int text_w(const char *s,int scale,int bold){int w=0;while(*s)w+=glyph_width_fx(utf8_next(&s),scale,bold);return w;}
/* Chunky game-show text: dark drop shadow under bold glyphs. */
static int text_fx(int x,int y,const char *s,uint32_t c,int scale){
    text_s(x+1,y+scale+1,s,0x14042e,64,scale,1);
    return text_s(x,y,s,c,64,scale,1);
}
static void text_center(int cx,int y,const char *s,uint32_t c,int scale,int fx){
    int x=cx-text_w(s,scale,fx||scale==2)/2;
    if(x<0)x=0;
    if(fx)text_fx(x,y,s,c,scale);else text_s(x,y,s,c,64,scale,0);
}
/* Break on a word boundary where possible, without splitting UTF-8.
 * Hard-wrap long unspaced strings and visibly mark clipped final lines.
 * With draw=0 only counts the lines the text would use. */
static int wrap_centre;
static int wrap_fx(int x,int y,const char *s,uint32_t c,int width,int lines,int pitch,int bold,int draw){
    int line=0;
    for(;line<lines&&*s;line++){
        while(*s==' ')s++;
        if(!*s)break;
        const char *end=s,*space=NULL;int used=0;
        while(*end){
            const char *next=end;unsigned cp=utf8_next(&next);
            int advance=glyph_width_fx(cp,1,bold);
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
                if(used+glyph_width_fx(cp,1,bold)+18>width||next-s>120)break;
                used+=glyph_width_fx(cp,1,bold);end=next;
            }
            n=(size_t)(end-s);memcpy(buf,s,n);memcpy(buf+n,"...",4);
            if(draw)text_s(x+(wrap_centre?(width-text_w(buf,1,bold))/2:0),y+line*pitch,buf,c,120,1,bold);
            return line+1;
        }
        if(*end&&space&&space>s)end=space;
        n=(size_t)(end-s);memcpy(buf,s,n);buf[n]=0;
        if(draw)text_s(x+(wrap_centre?(width-text_w(buf,1,bold))/2:0),y+line*pitch,buf,c,120,1,bold);
        s=end;
    }
    return line;
}
static void wrap_box(int x,int y,const char *s,uint32_t c,int width,int lines,int pitch){wrap_fx(x,y,s,c,width,lines,pitch,0,1);}
/* Centred message block for dialogs. */
static void message_box(int x,int y,int h,const char *s,uint32_t c,int width,int lines){
    wrap_centre=1;
    int n=wrap_fx(x,y,s,c,width,lines,19,1,0);
    if(n<1)n=1;
    wrap_fx(x,y+(h-(n-1)*19-16)/2,s,c,width,lines,19,1,1);
    wrap_centre=0;
}
/* Draw wrapped text centred vertically inside a box of height h. */
static void wrap_mid(int x,int y,int h,const char *s,uint32_t c,int width,int lines,int pitch,int bold){
    int n=wrap_fx(x,y,s,c,width,lines,pitch,bold,0);
    if(n<1)n=1;
    wrap_fx(x,y+(h-(n-1)*pitch-16)/2,s,c,width,lines,pitch,bold,1);
}

/* ---- Game-show palette and art ------------------------------------------ */
#define GOLD 0xffd23f
#define GOLD_DK 0xe08a12
#define INK 0x2a1466
#define WHITE 0xffffff
#define DIM 0xb9a8e8
#define FAINT 0x8a77c4
#define TILE_T 0x3e2790
#define TILE_B 0x2c1a6e
#define SEL_T 0x7a4dff
#define SEL_B 0x5330d6
#define GOOD_T 0x3fe08a
#define GOOD_B 0x16a35a
#define BAD_T 0xff6170
#define BAD_B 0xc8243f
#define WARN_T 0xffb340
#define WARN_B 0xe0701a
static const uint32_t badge_colors[4]={0xff4d7e,0x3d8bff,0x2fd67b,0xffb020};
enum {IC_NOTE,IC_DISC,IC_MIC,IC_PHONES,IC_PENCIL,IC_IMAGE,IC_HOURGLASS,IC_CLOUD,IC_FILM,IC_TV,IC_STAR,IC_GEAR,IC_TROPHY,IC_CALENDAR,IC_MEDAL,IC_BOX,IC_BULB,IC_GLOBE,IC_COLUMN,IC_FLASK,IC_BALL,IC_QUESTION,IC_HEART,IC_PEOPLE,IC_BACK,IC_CHECK,IC_CROSS,IC_LOCK,IC_FLAME,IC_PLAY,IC_INFO,IC_COUNT};
static const char *const icons[IC_COUNT][12]={
 {"...#######..","...#######..","...#.....#..","...#.....#..","...#.....#..","...#.....#..","...#.....#..",".###...###..","####..####..","####..####..",".##....##...","............"},
 {"....####....","..########..",".##########.",".####..####.","####....####","###..##..###","###..##..###","####....####",".####..####.",".##########.","..########..","....####...."},
 {"....####....","...######...","...######...","...######...","...######...",".#.######.#.",".#..####..#.","..#......#..","...######...",".....##.....",".....##.....","...######..."},
 {"...######...","..##....##..",".##......##.",".#........#.","##........##","##........##","###......###","####....####","####....####","####....####",".##......##.","............"},
 {"........##..",".......####.","......####..",".....####...","....####....","...####.....","..####......",".####.......",".###........","###.........","##..........","............"},
 {"############","#..........#","#......##..#","#......##..#","#...#......#","#..###..#..#","#.#####.##.#","############","............","............","............","............"},
 {"############",".##########.","..########..","...######...","....####....",".....##.....",".....##.....","....#..#....","...#.##.#...","..#.####.#..",".##########.","############"},
 {"............","............",".....###....","....#####...","..########..",".##########.","############","############",".##########.","............","............","............"},
 {"############","#.##.##.##.#","############","##........##","##........##","##........##","##........##","##........##","##........##","############","#.##.##.##.#","############"},
 {"..#......#..","...#....#...","....#..#....","############","#..........#","#..........#","#..........#","#..........#","#..........#","############","..##....##..","............"},
 {".....##.....",".....##.....","....####....","....####....","############",".##########.","..########..","...######...","...######...","..###..###..","..##....##..",".#........#."},
 {".....##.....","..#.####.#..",".##########.","..###..###..",".###....###.","####....####","####....####",".###....###.","..###..###..",".##########.","..#.####.#..",".....##....."},
 {"############","#.########.#","#.########.#",".#.######.#.","..########..","...######...","....####....",".....##.....",".....##.....","....####....","...######...","...######..."},
 {"..#......#..","############","############","#..........#","#.##.##.##.#","#.##.##.##.#","#..........#","#.##.##.##.#","#.##.##.##.#","#..........#","############","............"},
 {"##........##",".##......##.","..##....##..","...##..##...","....####....","...######...","..###..###..","..##.##.##..","..##.##.##..","..###..###..","...######...","....####...."},
 {"...######...","..#......#..",".#........#.","############","#....##....#","#....##....#","#..........#","#..........#","#..........#","#..........#","############","............"},
 {"....####....","..##....##..",".#........#.",".#........#.",".#...##...#.","..#..##..#..","...#.##.#...","....####....","....####....","....####....",".....##.....","............"},
 {"....####....","..##.##.##..",".#...##...#.",".##########.","#....##....#","#....##....#","############","#....##....#",".#...##...#.",".##########.","..##.##.##..","....####...."},
 {".....##.....","...######...",".##########.","############","............",".##..##..##.",".##..##..##.",".##..##..##.",".##..##..##.","............","############","############"},
 {"....####....",".....##.....",".....##.....",".....##.....","....#..#....","....#..#....","...#....#...","..#......#..",".#.######.#.","#.########.#","#.########.#",".##########."},
 {"....####....","..##.##.##..",".#...##...#.",".#.##..##.#.","#.#......#.#","#.#......#.#","#.#......#.#","#.#......#.#",".#.##..##.#.",".#...##...#.","..##.##.##..","....####...."},
 {"...######...","..##....##..",".##......##.","..........##",".........##.",".......###..",".....##.....",".....##.....","............",".....##.....",".....##.....","............"},
 {"............",".###....###.","#####..#####","############","############","############",".##########.","..########..","...######...","....####....",".....##.....","............"},
 {"..##....##..",".####..####.",".####..####.","..##....##..","............",".####..####.","######.#####","######.#####","######.#####","######.#####","............","............"},
 {"............","....#.......","...##.......","..###.......",".##########.","############",".##########.","..###.......","...##.......","....#.......","............","............"},
 {"............","..........##",".........###","........###.","##.....###..","###...###...",".###.###....","..#####.....","...###......","....#.......","............","............"},
 {"............",".##......##.",".###....###.","..###..###..","...######...","....####....","....####....","...######...","..###..###..",".###....###.",".##......##.","............"},
 {"....####....","...##..##...","..##....##..","..##....##..",".##########.",".##########.",".####..####.",".####..####.",".#####.####.",".##########.",".##########.","............"},
 {".....#......",".....##.....","....###.....","....####..#.","...#####.##.","..#########.","..#########.",".####.#####.",".###...####.",".###...####.","..###.####..","...######..."},
 {"............","...#........","...###......","...#####....","...#######..","...########.","...########.","...#######..","...#####....","...###......","...#........","............"},
 {".....##.....",".....##.....","............","....###.....",".....##.....",".....##.....",".....##.....",".....##.....",".....##.....",".....##.....","....####....","............"},
};
/* Icons are 12x12 pixel art, drawn smooth at any scale: the bitmap is
 * bilinearly interpolated and thresholded at 0.5 (which rounds the pixel
 * staircases into clean edges), 4x4 supersampled per output pixel. */
static float icon_at(int id,int i,int j){return i<0||j<0||i>11||j>11?0.0f:icons[id][j][i]=='#'?1.0f:0.0f;}
static void icon(int x,int y,int id,uint32_t c,int s){
    int n=12*s;
    float inv=1.0f/(float)s;
    for(int py=-1;py<=n;py++){
        int yy=y+py;
        if(yy<0||yy>=H)continue;
        for(int px=-1;px<=n;px++){
            int xx=x+px;
            if(xx<0||xx>=W)continue;
            unsigned hit=0;
            for(int sj=0;sj<4;sj++)for(int si=0;si<4;si++){
                float u=((float)px+0.125f+0.25f*(float)si)*inv-0.5f,v=((float)py+0.125f+0.25f*(float)sj)*inv-0.5f;
                int i0=(int)floorf(u),j0=(int)floorf(v);
                float fu=u-(float)i0,fv=v-(float)j0;
                float a=icon_at(id,i0,j0)*(1-fu)+icon_at(id,i0+1,j0)*fu;
                float b=icon_at(id,i0,j0+1)*(1-fu)+icon_at(id,i0+1,j0+1)*fu;
                hit+=a*(1-fv)+b*fv>=0.5f;
            }
            if(hit)PX(xx,yy)=lerp(PX(xx,yy),c,hit*16);
        }
    }
}
/* Coloured circular badge holding a white icon. */
static void icon_badge(int cx,int cy,int id,uint32_t color){
    disc(cx,cy+1,12,0x0a0222,0x0a0222);
    disc(cx,cy,12,lerp(color,WHITE,70),color);
    icon(cx-6,cy-6,id,WHITE,1);
}
static void big_badge(int cx,int cy,int id,uint32_t color){
    disc(cx,cy+3,22,0x0a0222,0x0a0222);
    disc(cx,cy,22,WHITE,0xd8ccff);
    disc(cx,cy,19,lerp(color,WHITE,70),color);
    blend_rect(cx-10,cy-16,20,6,WHITE,50);
    icon(cx-12,cy-12,id,WHITE,2);
}
/* Anti-aliased five-point star (4x4 supersampled), lit from the top. */
static int in_star(float px,float py,const float *vx,const float *vy){
    int in=0;
    for(int i=0,j=9;i<10;j=i++)
        if((vy[i]>py)!=(vy[j]>py)&&px<(vx[j]-vx[i])*(py-vy[i])/(vy[j]-vy[i])+vx[i])in=!in;
    return in;
}
static void star(int cx,int cy,int r,uint32_t top,uint32_t bot){
    float vx[10],vy[10];
    for(int i=0;i<10;i++){
        float a=-1.5707963f+(float)i*0.6283185f,rr=i&1?(float)r*0.45f:(float)r;
        vx[i]=(float)cx+rr*cosf(a);vy[i]=(float)cy+rr*sinf(a)+(float)r*0.1f;
    }
    for(int y=cy-r;y<=cy+r;y++)for(int x=cx-r;x<=cx+r;x++){
        if(x<0||x>=W||y<0||y>=H)continue;
        unsigned hit=0;
        for(int sy=0;sy<4;sy++)for(int sx=0;sx<4;sx++)hit+=in_star((float)x+0.125f+sx*0.25f,(float)y+0.125f+sy*0.25f,vx,vy);
        if(hit)PX(x,y)=lerp(PX(x,y),lerp(top,bot,(unsigned)((y-cy+r)*256/(2*r+1))),hit*16);
    }
}
static void bg_init(void){
    uint32_t *keep=fb;fb=bgbuf;
    for(int y=0;y<H;y++){
        uint32_t row=lerp(0x3a0f7a,0x0d0630,(unsigned)(y*256/H));
        for(int x=0;x<W;x++){
            float dx=(float)(x-187),dy=(float)(y+60);
            float d=sqrtf(dx*dx+dy*dy);
            float a=atan2f(dx,dy);
            int ray=((int)((a+3.14159f)*9.0f))&1;
            unsigned spot=d<330.0f?(unsigned)((330.0f-d)*70.0f/330.0f):0;
            uint32_t c=lerp(row,0x9a5cff,spot);
            if(ray&&y<240)c=lerp(c,0xffffff,(unsigned)(10*(240-y)/240));
            PX(x,y)=c;
        }
    }
    /* Twinkles, fixed so redraws never jitter. */
    uint32_t seed=0x51494a5a;
    for(int i=0;i<46;i++){
        seed=seed*1103515245u+12345u;int x=(int)((seed>>8)%W);
        seed=seed*1103515245u+12345u;int y=(int)((seed>>8)%H);
        seed=seed*1103515245u+12345u;unsigned a=60+(seed>>8)%120;
        uint32_t c=i%3==0?GOLD:i%3==1?0x7fe9ff:WHITE;
        PX(x,y)=lerp(PX(x,y),c,a);
        if(i%5==0){
            if(x>0)PX(x-1,y)=lerp(PX(x-1,y),c,a/2);
            if(x<W-1)PX(x+1,y)=lerp(PX(x+1,y),c,a/2);
            if(y>0)PX(x,y-1)=lerp(PX(x,y-1),c,a/2);
            if(y<H-1)PX(x,y+1)=lerp(PX(x,y+1),c,a/2);
        }
    }
    fb=keep;
}
static void clear_bg(void){
    if(stride==H)memcpy(fb,bgbuf,sizeof bgbuf);
    else for(int x=0;x<W;x++)memcpy(fb+(size_t)x*stride,bgbuf+(size_t)x*H,H*sizeof *fb);
}
/* Multicolour QUIIZ wordmark with an outline, like the emblem. */
static void wordmark(int x,int y,int scale){
    static const uint32_t col[5]={GOLD,0x5dfc8d,GOLD,GOLD,0x5dfc8d};
    static const char *const ch[5]={"Q","U","I","I","Z"};
    for(int i=0;i<5;i++){
        for(int ox=-2;ox<=2;ox++)for(int oy=-2;oy<=3;oy++)if(ox*ox+oy*oy<=6)text_s(x+ox,y+oy,ch[i],0x14042e,1,scale,1);
        text_s(x,y,ch[i],col[i],1,scale,1);
        x+=text_w(ch[i],scale,1)+1;
    }
}
static int chip(int right,int y,const char *s,uint32_t top,uint32_t bot,uint32_t ink){
    int w=text_w(s,1,1)+18,x=right-w;
    rbox(x,y,w,22,11,top,bot,256);
    text_s(x+9,y+3,s,ink,40,1,1);
    return x;
}
/* The Q2 panel has rounded corners; keep header items clear of them. */
#define HDR_INSET 44
static void header(const char *title){
    blend_rect(0,0,W,38,0x0a0326,120);
    rbox(0,37,W,2,0,0xff4fa3,0x38e1ff,256);
    for(int x=0;x<W;x++)PX(x,37)=lerp(0xff4fa3,GOLD,(unsigned)(x*256/W)),PX(x,38)=lerp(0x38e1ff,0xff4fa3,(unsigned)(x*256/W));
    wordmark(HDR_INSET,4,2);
    if(title&&*title)chip(W-HDR_INSET,8,title,0x5b36c8,0x3e2390,WHITE);
}
static void footer(const char *hint){
    blend_rect(0,296,W,24,0x0a0326,130);
    text_center(W/2,300,hint,DIM,1,0);
}
static void heading(int y,const char *s,uint32_t c){text_center(W/2,y,s,c,2,1);}
/* Standard selectable tile; returns ink colour for its label. */
static void tile(int x,int y,int w,int h,int active){
    shadow(x,y,w,h,10);
    if(active){
        glow(x,y,w,h,10,GOLD);
        rbox(x-2,y-2,w+4,h+4,12,GOLD,GOLD_DK,256);
        rbox(x,y,w,h,10,SEL_T,SEL_B,256);
        blend_rect(x+8,y+2,w-16,h/3,WHITE,26);
    }else{
        rbox(x,y,w,h,10,TILE_T,TILE_B,256);
        rbox(x+1,y+1,w-2,1,0,0x5a43b0,0x5a43b0,256);
    }
}
static void menu_row(int x,int y,int w,int h,const char *label,int ic,uint32_t color,int active){
    tile(x,y,w,h,active);
    if(ic>=0){
        int cy=y+h/2;
        disc(x+18,cy,11,active?lerp(color,WHITE,60):lerp(color,TILE_T,90),active?color:lerp(color,TILE_B,110));
        icon(x+12,cy-6,ic,WHITE,1);
    }
    int tx=ic>=0?x+38:x+14;
    text_s(tx,y+(h-16)/2,label,active?WHITE:0xe6defc,40,1,active);
    if(active)text_s(x+w-20,y+(h-16)/2,">",GOLD,1,1,1);
}
static void panel(int x,int y,int w,int h){
    shadow(x,y,w,h,12);
    rbox(x,y,w,h,12,0x2e1b72,0x1f1050,256);
    rbox(x,y,w,1,0,0x6a52c8,0x6a52c8,256);
}
static void scrollbar(int x,int y,int h,unsigned first,unsigned shown,unsigned total){
    rbox(x,y,4,h,2,0x2a1860,0x2a1860,256);
    if(total<=shown)return;
    int th=h*(int)shown/(int)total,ty=y+(h-th)*(int)first/(int)(total-shown);
    rbox(x,ty,4,th,2,GOLD,GOLD_DK,256);
}
static void stars(int cx,int y,unsigned earned){
    for(int i=0;i<3;i++){
        int big=i==1,r=big?24:18,x=cx+(i-1)*58,yy=y+(big?22:28);
        int lit=(unsigned)i<earned;
        star(x+2,yy+4,r+3,0x14042e,0x14042e);
        star(x,yy,r+3,lit?0xfff6c8:0x5a4a96,lit?GOLD_DK:0x3a2a70);
        star(x,yy,r,lit?0xffe680:0x3e2e7a,lit?0xffb800:0x2c1f5c);
    }
}
static const char *const kind_names[QZ_KIND_COUNT]={"Artist Quiz","Album Quiz","Name That Song","Name That Artist","Name That Album","Album Cover Quiz","Music Trivia","Movies","TV Shows","Entertainment Mix","General Knowledge","Geography","History","Science","Sports","All Trivia"};
static const int kind_icons[QZ_KIND_COUNT]={IC_MIC,IC_DISC,IC_NOTE,IC_PHONES,IC_DISC,IC_IMAGE,IC_HOURGLASS,IC_FILM,IC_TV,IC_STAR,IC_BULB,IC_GLOBE,IC_COLUMN,IC_FLASK,IC_BALL,IC_QUESTION};
static const uint32_t kind_colors[QZ_KIND_COUNT]={0xff4fa3,0xff4fa3,0xff4fa3,0xff4fa3,0xff4fa3,0xff4fa3,0x2ec8ff,0xff8a2e,0xff8a2e,0xff8a2e,0x2fd67b,0x2fd67b,0x2fd67b,0x2fd67b,0x2fd67b,0x2fd67b};

static void title_screen(int loading){
    static const uint16_t backdrop=((12>>3)<<11)|((8>>2)<<5)|(37>>3);
    clear_bg();
    for(int x=0;x<W;x++)for(int y=0;y<264;y++){
        uint16_t p=title_pixels[y*W+x];
        if(p==backdrop)continue;
        unsigned r=(p>>11)&31,g=(p>>5)&63,b=p&31;
        PX(x,y)=((r*255/31)<<16)|((g*255/63)<<8)|(b*255/31);
    }
    if(loading){
        text_center(W/2,270,"Loading library...",DIM,1,0);
        rbox(60,294,255,12,6,0x1a0d48,0x1a0d48,256);
        rbox(60,294,96,12,6,0xff4fa3,0x38e1ff,256);
    }else{
        int w=250,x=(W-w)/2;
        glow(x,272,w,36,18,GOLD);
        rbox(x-2,270,w+4,40,20,GOLD,GOLD_DK,256);
        rbox(x,272,w,36,18,0xff5fa8,0xd61f78,256);
        blend_rect(x+14,274,w-28,10,WHITE,40);
        text_center(W/2,282,"PRESS CENTRE TO START",WHITE,1,1);
    }
    present();
}
static int audio_ui;
static uint32_t timer_color(unsigned left,unsigned total){
    return left*4<=total?BAD_T:left*2<=total?GOLD:0x3fe08a;
}
static void question_header(const qz_ui *u){
    char b[48];
    blend_rect(0,0,W,38,0x0a0326,120);
    for(int x=0;x<W;x++)PX(x,37)=lerp(0xff4fa3,GOLD,(unsigned)(x*256/W)),PX(x,38)=lerp(0x38e1ff,0xff4fa3,(unsigned)(x*256/W));
    unsigned k=u->question.kind<QZ_KIND_COUNT?u->question.kind:u->kind;
    if(k>=QZ_KIND_COUNT)k=QZ_ALL_TRIVIA;
    disc(HDR_INSET+10,19,12,lerp(kind_colors[k],WHITE,70),kind_colors[k]);
    icon(HDR_INSET+4,13,kind_icons[k],WHITE,1);
    unsigned shown=u->view==UI_FEEDBACK?u->session.answered:u->session.answered+1;
    snprintf(b,sizeof b,"Q%u",shown);
    int x=text_fx(HDR_INSET+28,4,b,WHITE,2);
    if(!u->survival){snprintf(b,sizeof b,"/%u",u->session.limit);text_s(x+2,14,b,DIM,8,1,1);}
    unsigned score=u->session.score;
    if(u->view==UI_FEEDBACK){unsigned age=now_ms()-u->feedback_at;if(age<450)score=u->previous_score+(u->session.score-u->previous_score)*age/450;}
    if(u->multiplayer)score=u->player_points[u->player];
    snprintf(b,sizeof b,"%u",score);
    int right=W-HDR_INSET,w=text_w(b,1,1)+34,cx=right-w;
    rbox(cx,8,w,22,11,0x24105c,0x24105c,256);
    rbox(cx,8,w,22,11,GOLD,GOLD,50);
    icon(cx+6,13,IC_STAR,GOLD,1);
    text_s(cx+24,11,b,WHITE,12,1,1);
    right=cx-6;
    if(u->survival){
        for(unsigned i=0;i<3;i++)icon(right-14*(3-(int)i)+2,13,IC_HEART,i<u->lives?0xff4d6d:0x4a3a86,1);
    }else if(u->multiplayer){
        snprintf(b,sizeof b,"P%u",u->player+1);
        chip(right,8,b,u->player?0x2ec8ff:0xff4fa3,u->player?0x1a7fd6:0xd61f78,WHITE);
    }else if(u->session.streak>=2){
        snprintf(b,sizeof b,"x%u",u->session.streak);
        int w2=text_w(b,1,1)+30,x2=right-w2;
        rbox(x2,8,w2,22,11,WARN_T,0xe0401a,256);
        icon(x2+5,13,IC_FLAME,0xfff1a8,1);
        text_s(x2+20,11,b,WHITE,6,1,1);
    }
}
static void progress_pips(const qz_ui *u){
    unsigned n=u->session.limit;
    if(u->survival||n<2||n>QZ_MAX_ROUND)return;
    int gap=3,w=(355-gap*((int)n-1))/(int)n;
    int total=w*(int)n+gap*((int)n-1),x=(W-total)/2;
    unsigned current=u->view==UI_FEEDBACK?u->session.answered-1:u->session.answered;
    for(unsigned i=0;i<n;i++){
        uint32_t c=0x2a1860;
        if(i<u->history_count&&u->history[i].answered&&!u->replay)c=u->history[i].correct?0x3fe08a:BAD_T;
        else if(i<current)c=0x7a68b8;
        if(i==current&&u->view==UI_QUESTION)c=GOLD;
        rbox(x+(int)i*(w+gap),42,w,5,2,c,c,256);
    }
}
static void question_card(const qz_ui *u,int y,int h,int lines){
    shadow(10,y,355,h,12);
    rbox(10,y,355,h,12,0xffffff,0xe6ddff,256);
    rbox(10,y+h-4,355,4,2,0xcbbcf5,0xcbbcf5,256);
    int audio=u->question.audio_path[0]!=0;
    int th=audio?h-22:h;
    wrap_mid(22,y,th,u->question.prompt,INK,331,audio?2:lines,18,1);
    if(audio){
        const char *s=audio_ui==1?"Preparing audio...":audio_ui==2?"Now playing - listen!":"Press Play to replay";
        int w=text_w(s,1,1)+30,x=(W-w)/2;
        rbox(x,y+h-24,w,20,10,0x7a4dff,0x5330d6,256);
        icon(x+7,y+h-20,IC_NOTE,WHITE,1);
        text_s(x+22,y+h-22,s,WHITE,40,1,1);
    }
}
static void timer_bar(const qz_ui *u){
    char b[16];
    if(u->media_wait){text_center(W/2,276,"Get ready...",GOLD,1,1);return;}
    if(u->practice){
        int w=150,x=(W-w)/2;
        rbox(x,272,w,22,11,0x2a1860,0x2a1860,256);
        text_center(W/2,275,"PRACTICE - NO TIMER",DIM,1,0);
        return;
    }
    unsigned left=u->elapsed<u->duration?u->duration-u->elapsed:0;
    uint32_t c=timer_color(left,u->duration);
    rbox(10,277,312,12,6,0x1a0d48,0x1a0d48,256);
    int fill=(int)(312u*left/u->duration);
    if(fill>0)rbox(10,277,fill<12?12:fill,12,6,lerp(c,WHITE,90),c,256);
    blend_rect(16,278,fill>12?fill-12:0,3,WHITE,60);
    int pulse=left<=5000&&(left/250)%2==0;
    disc(344,282,pulse?17:16,lerp(c,WHITE,60),lerp(c,0x000000,40));
    disc(344,282,12,0x1a0d48,0x2a1860);
    snprintf(b,sizeof b,"%u",(left+999)/1000);
    text_center(344,274,b,WHITE,1,1);
}
static void confetti(unsigned age){
    static const uint32_t col[6]={0xff4fa3,0x38e1ff,GOLD,0x5dfc8d,0xff8a2e,WHITE};
    float t=(age>550?550:age)/1000.0f;
    for(int i=0;i<34;i++){
        float vx=(float)((i*53)%300-150),vy=-(float)(260+(i*97)%220);
        int x=187+(int)(vx*t),y=290+(int)(vy*t+520.0f*t*t);
        if(y<44||y>292)continue;
        int w=i%3?3:5,h=i%3?5:3;
        rect(x,y,w,h,col[i%6]);
    }
}
static void feedback_banner(const qz_ui *u){
    unsigned age=now_ms()-u->feedback_at;
    int right=!strcmp(u->message,"Correct!"),late=!strcmp(u->message,"Time is up!");
    int slide=age<220?(int)(220-age)*40/220:0;
    int shake=!right&&age<360?((age/45)%2?5:-5):0;
    int x=14+shake,y=268+slide,w=347,h=48;
    if(right)confetti(age);
    shadow(x,y,w,h,16);
    rbox(x-2,y-2,w+4,h+4,18,WHITE,0xd8ccff,256);
    rbox(x,y,w,h,16,right?GOOD_T:late?WARN_T:BAD_T,right?GOOD_B:late?WARN_B:BAD_B,256);
    blend_rect(x+14,y+3,w-28,12,WHITE,40);
    disc(x+26,y+24,15,WHITE,0xe8e0ff);
    icon(x+20,y+18,right?IC_CHECK:late?IC_HOURGLASS:IC_CROSS,right?GOOD_B:late?WARN_B:BAD_B,1);
    text_fx(x+50,y+8,right?"CORRECT!":late?"TIME'S UP!":"WRONG!",WHITE,2);
    char b[24];
    if(right){
        unsigned gained=u->session.score-u->previous_score;
        if(u->practice)snprintf(b,sizeof b,"Nice!");
        else snprintf(b,sizeof b,"+%u",gained);
        int bw=text_w(b,2,1);
        text_fx(x+w-14-bw,y+8,b,0xfff6b0,2);
        if(u->session.streak>=3){
            snprintf(b,sizeof b,"%u IN A ROW!",u->session.streak);
            int sw=text_w(b,1,1)+16,sx=x+w-sw-10;
            rbox(sx,y-14,sw,20,10,WARN_T,0xe0401a,256);
            text_s(sx+8,y-12,b,WHITE,16,1,1);
        }
    }else text_s(x+w-110,y+16,"Centre: next",0xffe6ea,14,1,0);
}
static void answer_tiles(const qz_ui *u,int left){
    int fb_mode=u->view==UI_FEEDBACK,wrong=fb_mode&&!strcmp(u->message,"Incorrect.");
    for(int i=0;i<4;i++){
        int y=120+i*37,w=365-left,h=33;
        int correct=fb_mode&&i==(int)u->question.correct,missed=wrong&&i==(int)u->selected;
        int active=!fb_mode&&i==(int)u->selected;
        if(correct||missed){
            shadow(left,y,w,h,10);
            rbox(left-2,y-2,w+4,h+4,12,WHITE,0xd8ccff,256);
            rbox(left,y,w,h,10,correct?GOOD_T:BAD_T,correct?GOOD_B:BAD_B,256);
        }else{
            tile(left,y,w,h,active);
            if(fb_mode)rbox(left,y,w,h,10,0x1a0d48,0x1a0d48,110);
        }
        uint32_t bc=badge_colors[i];
        if(fb_mode&&!correct&&!missed)bc=lerp(bc,TILE_B,150);
        disc(left+17,y+16,12,0x0a0222,0x0a0222);
        disc(left+17,y+15,12,lerp(bc,WHITE,80),bc);
        char label[2]={(char)('A'+i),0};
        text_s(left+13,y+7,label,WHITE,1,1,1);
        uint32_t ink=correct||missed||active?WHITE:fb_mode?0x9d8fcf:0xe6defc;
        int tw=w-(correct||missed?62:44);
        char hint[QZ_TEXT];const char *text=u->question.choices[i];
        if(qz_ui_hidden_choices(u)){qz_ui_hint(text,hint,sizeof hint);text=hint;}
        wrap_mid(left+36,y,h,text,ink,tw,2,16,active||correct);
        if(correct)icon(left+w-20,y+10,IC_CHECK,WHITE,1);
        if(missed)icon(left+w-20,y+10,IC_CROSS,WHITE,1);
    }
}
static void boolean_view(const qz_ui *u){
    int fb_mode=u->view==UI_FEEDBACK;
    panel(10,120,355,58);
    text_s(22,124,"TRUE OR FALSE?",GOLD,20,1,1);
    wrap_box(22,142,u->question.choices[u->truth_choice],WHITE,331,2,17);
    unsigned truth=u->truth_choice==u->question.correct?0:1;
    for(int i=0;i<2;i++){
        int x=10+i*182,y=188,w=173,h=72;
        int correct=fb_mode&&(unsigned)i==truth,missed=fb_mode&&(unsigned)i==u->selected&&!correct;
        int active=!fb_mode&&(unsigned)i==u->selected;
        if(correct||missed){
            shadow(x,y,w,h,14);
            rbox(x-2,y-2,w+4,h+4,16,WHITE,0xd8ccff,256);
            rbox(x,y,w,h,14,correct?GOOD_T:BAD_T,correct?GOOD_B:BAD_B,256);
        }else{
            tile(x,y,w,h,active);
            if(fb_mode)rbox(x,y,w,h,14,0x1a0d48,0x1a0d48,110);
        }
        uint32_t bc=i?0xff4d6d:0x2fd67b;
        disc(x+28,y+36,16,lerp(bc,WHITE,80),bc);
        icon(x+22,y+30,i?IC_CROSS:IC_CHECK,WHITE,1);
        text_fx(x+54,y+20,i?"FALSE":"TRUE",WHITE,2);
    }
}
static void typing_view(const qz_ui *u){
    const char *label=u->format==QZ_SCRAMBLE?"UNSCRAMBLE IT!":u->format==QZ_MISSING?"FILL IN THE BLANKS":"SPELL IT OUT";
    int lw=text_w(label,1,1)+20;
    rbox(10,120,lw,20,10,0xff4fa3,0xd61f78,256);
    text_s(20,122,label,WHITE,24,1,1);
    if(u->format==QZ_SCRAMBLE){
        int n=(int)strlen(u->clue),x=lw+18;
        if(x+n*14>W-8)x=W-8-n*14;
        for(int i=0;i<n;i++){
            if(u->clue[i]==' ')continue;
            char c[2]={u->clue[i],0};
            rbox(x+i*14,118,12,24,3,0xfff6c8,GOLD,256);
            text_s(x+i*14+2,122,c,INK,1,1,1);
        }
    }
    rbox(8,146,359,32,10,GOLD,GOLD_DK,256);
    rbox(10,148,355,28,9,0x14083a,0x241258,256);
    int end=text_s(20,154,u->typed[0]?u->typed:"",WHITE,28,1,1);
    if(u->view!=UI_FEEDBACK&&u->format!=QZ_MISSING)rect(end+1,153,2,18,GOLD);
    if(u->format==QZ_MISSING&&u->cursor<u->typed_len&&u->view!=UI_FEEDBACK)rect(20+(int)u->cursor*9,171,8,2,GOLD);
    if(u->view==UI_FEEDBACK){
        panel(10,186,355,64);
        text_s(22,192,"THE ANSWER",GOLD,20,1,1);
        wrap_fx(22,212,u->question.choices[u->question.correct],0x9dffc8,331,2,17,1,1);
        return;
    }
    unsigned slots=qz_ui_key_count(u);
    for(int i=-3;i<=3;i++){
        unsigned k=(unsigned)((int)(u->keyboard%slots)+(int)slots*2+i)%slots;
        int x=14+(i+3)*50,y=196,w=45,h=36;
        char key[8];qz_ui_key_label(u,k,key);
        if(i==0){
            glow(x-3,y-4,w+6,h+8,10,GOLD);
            rbox(x-3,y-4,w+6,h+8,10,0xfff1a8,GOLD,256);
            rbox(x-3,y+h+1,w+6,3,2,GOLD_DK,GOLD_DK,256);
            text_center(x+w/2,y+6,key,INK,1,0);
            text_center(x+w/2+1,y+6,key,INK,1,0);
        }else{
            rbox(x,y,w,h,8,TILE_T,TILE_B,256);
            rbox(x,y+h-3,w,3,2,0x1a0d48,0x1a0d48,256);
            text_center(x+w/2,y+9,key,i<-1||i>1?FAINT:0xe6defc,1,0);
        }
    }
    text_center(W/2,246,u->format==QZ_SPELL?"Wheel: letter  ++: more letters  Back: erase":"Wheel: letter  Back: erase  Play: submit",FAINT,1,0);
}
static void render(const qz_ui *u,const qz_cover *cover,const qz_sync_job *job){
    clear_bg();
    if(u->view==UI_HOME){
        static const uint16_t backdrop=((12>>3)<<11)|((8>>2)<<5)|(37>>3);
        /* Compact title emblem: 3x3 average leaves space for all home rows. */
        for(int y=0;y<88;y++)for(int x=0;x<125;x++){
            unsigned r=0,g=0,b=0,n=0;
            for(int j=0;j<3;j++)for(int i=0;i<3;i++){
                uint16_t p=title_pixels[(y*3+j)*W+x*3+i];
                if(p==backdrop)continue;
                r+=(p>>11)&31;g+=(p>>5)&63;b+=p&31;n++;
            }
            if(!n)continue;
            uint32_t c=((r*255/31/n)<<16)|((g*255/63/n)<<8)|(b*255/31/n);
            int px=125+x,py=2+y;
            PX(px,py)=lerp(PX(px,py),c,n*256/9);
        }
        int qp=u->home_row==0,x=20,y=94,w=335,h=60;
        shadow(x,y,w,h,18);
        if(qp){glow(x,y,w,h,18,GOLD);rbox(x-3,y-3,w+6,h+6,21,GOLD,GOLD_DK,256);}
        rbox(x,y,w,h,18,0xff5fa8,0xff7a2e,256);
        if(!qp)rbox(x,y,w,h,18,0x1a0d48,0x1a0d48,90);
        rbox(x+10,y+4,w-20,26,13,WHITE,WHITE,34);
        disc(x+44,y+h/2+2,23,0x8a1450,0x8a1450);
        disc(x+44,y+h/2,23,WHITE,0xffe2ef);
        icon(x+44-16,y+h/2-18,IC_PLAY,qp?0xff3d8f:0xc0507e,3);
        text_fx(x+86,y+5,"START GAME",WHITE,2);
        text_s(x+88,y+37,"Quick Play - every question type",qp?0xfff2f7:0xe8c8dc,40,1,1);
        menu_row(40,162,295,30,"Game Modes",IC_STAR,0x9b7bff,u->home_row==1);
        menu_row(40,196,295,30,"Multiplayer",IC_PEOPLE,0xff4d6d,u->home_row==2);
        menu_row(40,230,295,30,"Settings",IC_GEAR,0x2ec8ff,u->home_row==3);
        menu_row(40,264,295,30,"Exit",IC_BACK,0x8a94b8,u->home_row==4);
        footer(qp?"Centre: start   Back: exit":"Centre: open   Back: exit");
    }else if(u->view==UI_ABOUT){
        header("ABOUT");
        if(!u->about_page){
            panel(14,46,347,74);
            wordmark(30,54,2);
            int vw=text_w("v" QZ_VERSION,1,1)+18;
            rbox(30,94,vw,20,10,GOLD,GOLD_DK,256);
            text_s(39,96,"v" QZ_VERSION,INK,30,1,1);
            text_s(150,58,"The music & trivia",WHITE,30,1,1);
            text_s(150,76,"game show for Q2 Pod",WHITE,30,1,1);
            text_s(150,96,"Inspired by iPod iQuiz",DIM,30,1,0);
            static const char *lines[]={
                "Quiz yourself on your own music library:",
                "songs, artists, albums and covers, plus",
                "offline trivia, daily challenges, survival",
                "and pass-the-Q2 two-player games.",
            };
            for(int i=0;i<4;i++)text_s(22,130+i*18,lines[i],0xe6defc,48,1,0);
            panel(14,210,347,76);
            text_s(26,216,"Made by Lampson Nguyen",GOLD,40,1,1);
            text_s(26,236,"github.com/lampsonlnguyen/q2-quiiz",DIM,44,1,0);
            text_s(26,256,"Free software: GNU GPL v3",DIM,40,1,0);
            footer("Wheel: credits   Back: settings");
        }else{
            static const char *role[]={"Created by","Platform","Inspiration","Library format","Display tips","Font fallback","Fonts","Font engine","Database","Music facts"};
            static const char *who[]={"Lampson Nguyen","Q2 Pod - DiamondBond","iQuiz for iPod","q2-mixtape - DiamondBond","Q2-PSXEmu, Pocket Boy","Q2-Hero - Carbon-66","DejaVu Sans","stb_truetype - S. Barrett","SQLite","MusicBrainz, Wikidata"};
            heading(42,"CREDITS",GOLD);
            panel(14,76,347,214);
            for(int i=0;i<10;i++){
                int y=82+i*20;
                text_s(26,y,role[i],DIM,20,1,0);
                text_s(132,y,who[i],i==0?GOLD:WHITE,34,1,1);
            }
            footer("Wheel: about   Back: settings");
        }
    }else if(u->view==UI_MENU){
        static const char *items[]={"Artist Quiz","Album Quiz","Practice","Name That Song","Name That Artist","Name That Album","Album Cover Quiz","Music Trivia","Sync Music Trivia","Movies","TV Shows","Entertainment Mix","High Scores","Daily Challenge","Achievements","Quiz Packs","General Knowledge","Geography","History","Science","Sports","All Trivia","Survival"};
        static const char *groups[]={"MY LIBRARY","MY LIBRARY","PRACTICE","MY LIBRARY","MY LIBRARY","MY LIBRARY","MY LIBRARY","MUSIC TRIVIA","MUSIC TRIVIA","ENTERTAINMENT","ENTERTAINMENT","ENTERTAINMENT","RECORDS","DAILY","RECORDS","OPTIONS","TRIVIA","TRIVIA","TRIVIA","TRIVIA","TRIVIA","TRIVIA","CHALLENGE"};
        static const int ic[]={IC_MIC,IC_DISC,IC_PENCIL,IC_NOTE,IC_PHONES,IC_DISC,IC_IMAGE,IC_HOURGLASS,IC_CLOUD,IC_FILM,IC_TV,IC_STAR,IC_TROPHY,IC_CALENDAR,IC_MEDAL,IC_BOX,IC_BULB,IC_GLOBE,IC_COLUMN,IC_FLASK,IC_BALL,IC_QUESTION,IC_HEART};
        static const uint32_t gc[]={0xff4fa3,0xff4fa3,0x9b7bff,0xff4fa3,0xff4fa3,0xff4fa3,0xff4fa3,0x2ec8ff,0x2ec8ff,0xff8a2e,0xff8a2e,0xff8a2e,0xffb020,0xffb020,0xffb020,0x8a94b8,0x2fd67b,0x2fd67b,0x2fd67b,0x2fd67b,0x2fd67b,0x2fd67b,0xff4d6d};
        header(groups[u->menu]);
        int first=(int)u->menu-3;
        if(first<0)first=0;
        if(first>QZ_MENU_COUNT-7)first=QZ_MENU_COUNT-7;
        for(int i=0;i<7;i++){
            int index=first+i;
            if(index!=(int)u->menu)menu_row(14,48+i*35,344,30,items[index],ic[index],gc[index],0);
        }
        int a=(int)u->menu-first;
        menu_row(14,48+a*35,344,30,items[u->menu],ic[u->menu],gc[u->menu],1);
        scrollbar(366,48,240,(unsigned)first,7,QZ_MENU_COUNT);
        footer("Wheel: browse   Centre: play   Back: home");
    }else if(u->view==UI_PRACTICE||u->view==UI_SURVIVAL||u->view==UI_MULTIPLAYER){
        header(u->view==UI_SURVIVAL?"SURVIVAL":u->view==UI_MULTIPLAYER?"2 PLAYERS":"PRACTICE");
        const char *sub=u->view==UI_SURVIVAL?"Three lives. How far can you go?":u->view==UI_MULTIPLAYER?"Pass and play - take turns!":"No timer. Learn at your own pace.";
        text_center(W/2,46,sub,GOLD,1,0);
        int first=u->practice_row>=6?(int)u->practice_row-6:0;
        for(int i=0;i<7&&first+i<QZ_KIND_COUNT+1;i++){
            int k=first+i,active=k==(int)u->practice_row;
            if(k<QZ_KIND_COUNT)menu_row(14,68+i*32,344,28,kind_names[k],kind_icons[k],kind_colors[k],active);
            else menu_row(14,68+i*32,344,28,"Back",IC_BACK,0x8a94b8,active);
        }
        scrollbar(366,68,220,(unsigned)first,7,QZ_KIND_COUNT+1);
        footer(u->view==UI_MULTIPLAYER?"Wheel: category   Centre: start   Back: home":"Wheel: category   Centre: start   Back: menu");
    }else if(u->view==UI_PACKS){
        char b[64];header("QUIZ PACKS");
        panel(10,46,355,48);
        icon_badge(32,70,IC_BOX,0xff8a2e);
        if(u->pack_slot)snprintf(b,sizeof b,"Community %u%s",u->pack_slot,u->pack_slot==u->active_pack?"  ACTIVE":"");
        else snprintf(b,sizeof b,"Official pack%s",u->active_pack==0?"  ACTIVE":"");
        text_s(52,52,b,WHITE,30,1,1);
        if(u->pack_bytes)snprintf(b,sizeof b,"Film %u  TV %u  Other %u",u->pack_movies,u->pack_tv,u->pack_other);
        else strcpy(b,"Empty or invalid slot");
        text_s(52,72,b,DIM,30,1,0);
        static const char *items[]={"Install / update from SD","Remove selected pack","Download official pack","Use selected pack","Next pack slot","Back"};
        static const int pic[]={IC_BOX,IC_CROSS,IC_CLOUD,IC_CHECK,IC_PLAY,IC_BACK};
        for(int i=0;i<6;i++)menu_row(14,101+i*32,344,28,items[i],pic[i],i==1?0xff4d6d:0xff8a2e,u->pack_row==(unsigned)i);
        footer(u->pack_staged?"incoming.db found on SD card":"Copy incoming.db to .quiiz to install");
    }else if(u->view==UI_PACK_CONFIRM){
        header("QUIZ PACKS");
        panel(20,60,335,160);
        big_badge(W/2,98,IC_QUESTION,0xff8a2e);
        message_box(36,126,84,u->pack_action==2?"Download official pack from GitHub?":u->pack_action==1?"Remove selected pack?":u->pack_action==3?"Use selected pack for trivia?":"Validate incoming.db and replace selected slot?",WHITE,303,3);
        menu_row(70,232,235,30,"Yes, do it",IC_CHECK,0x2fd67b,1);
        footer("Centre: confirm   Back: cancel");
    }else if(u->view==UI_PACK_DOWNLOAD){
        char b[64];header("DOWNLOADING");
        panel(20,60,335,160);
        big_badge(W/2,98,IC_CLOUD,0x2ec8ff);
        text_center(W/2,130,"Entertainment pack",WHITE,1,1);
        snprintf(b,sizeof b,"Received %u KiB",u->download_bytes/1024);
        text_center(W/2,154,b,DIM,1,0);
        text_center(W/2,184,u->download_cancel?"Cancelling...":u->download_connecting?"Connecting to Wi-Fi...":u->download_validating?"Validating database...":"Downloading via HTTPS...",GOLD,1,0);
        footer("Back: cancel");
    }else if(u->view==UI_PACK_WORK){
        header("QUIZ PACKS");
        panel(20,100,335,80);
        text_center(W/2,132,"Checking local pack...",WHITE,1,1);
    }else if(u->view==UI_PACK_RESULT){
        header("QUIZ PACKS");
        panel(20,60,335,170);
        big_badge(W/2,98,IC_BOX,0xff8a2e);
        message_box(36,126,94,u->message,WHITE,303,4);
        footer("Centre: back to Quiz Packs");
    }else if(u->view==UI_ACHIEVEMENTS){
        qz_stats stats;char b[64];
        header(u->achievement_row?"STATISTICS":"ACHIEVEMENTS");
        if(qz_stats_load(STATE_PATH,&stats)){panel(20,100,335,80);text_center(W/2,132,"Statistics unavailable",WHITE,1,1);}
        else if(!u->achievement_row){
            static const char *names[]={"First round","Perfect round","Five in a row","100 correct answers","10 spelling answers","7 daily challenges","50 completed rounds"};
            unsigned mask=qz_achievements(&stats),got=0;
            for(unsigned i=0;i<7;i++){
                unsigned earned=mask&(1u<<i);got+=!!earned;
                int y=46+(int)i*35;
                if(earned){shadow(14,y,347,30,10);rbox(14,y,347,30,10,0x4a2fa8,0x33208a,256);rbox(14,y,4,30,2,GOLD,GOLD_DK,256);}
                else rbox(14,y,347,30,10,0x22134f,0x1c0f44,256);
                disc(36,y+15,11,earned?0xfff1a8:0x3a2a70,earned?GOLD_DK:0x2c1f5c);
                icon(30,y+9,earned?IC_MEDAL:IC_LOCK,earned?WHITE:0x6a5aa0,1);
                text_s(56,y+7,names[i],earned?WHITE:0x7c6db4,26,1,earned!=0);
                if(earned)icon(336,y+9,IC_CHECK,0x5dfc8d,1);
            }
            snprintf(b,sizeof b,"%u of 7 unlocked   Wheel: stats",got);
            footer(b);
        }else{
            static const char *labels[]={"ROUNDS","ANSWERS","CORRECT","ACCURACY","BEST STREAK","LETTER ANSWERS","TOTAL POINTS"};
            unsigned vals[7]={stats.rounds,stats.answered,stats.correct,stats.answered?(unsigned)(100ULL*stats.correct/stats.answered):0,stats.streak,stats.typed,stats.points};
            static const uint32_t cols[7]={0x9b7bff,0x2ec8ff,0x2fd67b,GOLD,0xff8a2e,0xff4fa3,GOLD};
            for(int i=0;i<7;i++){
                int full=i==6,x=full?14:14+(i%2)*176,y=46+(i/2)*58,w=full?347:171;
                panel(x,y,w,52);
                rbox(x,y+8,4,36,2,cols[i],cols[i],256);
                text_s(x+14,y+6,labels[i],DIM,20,1,0);
                snprintf(b,sizeof b,i==3?"%u%%":"%u",vals[i]);
                text_fx(x+14,y+20,b,WHITE,2);
            }
            footer("Wheel: achievements   Back: menu");
        }
    }else if(u->view==UI_DAILY){
        char b[64];header("DAILY CHALLENGE");
        panel(14,48,347,96);
        icon(30,64,IC_CALENDAR,0x14042e,5);
        icon(28,62,IC_CALENDAR,GOLD,5);
        if(!u->day){text_s(104,70,"Set the device date",WHITE,24,1,1);text_s(104,92,"to unlock today's quiz.",DIM,26,1,0);}
        else{
            snprintf(b,sizeof b,"%04u-%02u-%02u",u->day/10000,u->day/100%100,u->day%100);
            text_fx(104,58,b,WHITE,2);
            if(u->daily_done){snprintf(b,sizeof b,"%u pts - %u/10 correct",u->daily_points,u->daily_correct);text_s(104,98,b,0x9dffc8,28,1,1);}
            else text_s(104,98,"10 questions - one shot!",DIM,28,1,0);
            text_s(104,118,"Same quiz all day, offline",FAINT,30,1,0);
        }
        const char *items[]={u->daily_done?"Completed today":u->daily_available?"Play today's challenge":"Score storage unavailable","Practice today's quiz","Back"};
        static const int dic[]={IC_PLAY,IC_PENCIL,IC_BACK};
        for(int i=0;i<3;i++)menu_row(14,158+i*42,344,34,items[i],dic[i],i==0?(u->daily_done?0x2fd67b:0xffb020):i==1?0x9b7bff:0x8a94b8,u->daily_row==(unsigned)i);
        footer("Centre: select   Back: menu");
    }else if(u->view==UI_SCORES){
        qz_record best;char b[64];
        header(u->score_survival?"SURVIVAL":"HIGH SCORES");
        int mixrow=u->score_row==0;
        unsigned k=mixrow?QZ_KIND_COUNT:u->score_row-1;
        panel(14,48,347,58);
        icon_badge(40,77,mixrow?IC_PLAY:kind_icons[k],mixrow?0xff5fa8:kind_colors[k]);
        text_s(62,56,mixrow?"Quick Play":kind_names[k],WHITE,28,1,1);
        const char *levels[]={"Normal","Easy","Hard"};
        snprintf(b,sizeof b,"%s - %u questions",levels[u->difficulty],u->score_survival?20:u->round_length);
        text_s(62,78,b,DIM,30,1,0);
        if(!(u->score_survival?qz_survival_load(STATE_PATH,(qz_kind)k,u->difficulty,u->variety,u->active_pack,&best):qz_record_load_slot(STATE_PATH,(qz_kind)k,u->difficulty,u->round_length,u->variety,u->active_pack,&best))){
            icon(W/2-24+3,118+3,IC_TROPHY,0x14042e,4);
            icon(W/2-24,118,IC_TROPHY,GOLD,4);
            snprintf(b,sizeof b,"%u",best.points);
            text_center(W/2,170,b,WHITE,2,1);
            text_center(W/2,204,"BEST POINTS",GOLD,1,1);
            panel(14,228,171,50);panel(190,228,171,50);
            snprintf(b,sizeof b,"%u",best.correct);text_center(99,232,b,WHITE,1,1);text_center(99,254,"best correct",DIM,1,0);
            snprintf(b,sizeof b,"%u",best.played);text_center(275,232,b,WHITE,1,1);text_center(275,254,"rounds played",DIM,1,0);
        }else{panel(20,140,335,60);text_center(W/2,162,"Score storage unavailable",DIM,1,0);}
        if(mixrow)footer("Wheel: category   Every question type");
        else if(k>=QZ_MOVIE){
            if(u->active_pack)snprintf(b,sizeof b,"Community pack %u   Wheel: category",u->active_pack);
            else snprintf(b,sizeof b,"Official pack   Wheel: category");
            footer(b);
        }else footer("Wheel: category   Centre: score type");
    }else if(u->view==UI_SETTINGS){
        char b[64];const char *difficulty[]={"Normal","Easy","Hard"};
        const char *variety[]={"Multiple choice","Mixed","More variety"};
        static const char *labels[]={"Timer","Questions","Question style","Game sounds","Background music","About","Done"};
        static const int sic[]={IC_HOURGLASS,IC_QUESTION,IC_STAR,IC_NOTE,IC_NOTE,IC_INFO,IC_CHECK};
        static const uint32_t scol[]={0xff8a2e,0x2ec8ff,0xff4fa3,0x9b7bff,0x2ec8ff,0x2ec8ff,0x2fd67b};
        header("SETTINGS");
        for(int i=0;i<QZ_SETTINGS_COUNT;i++){
            int y=46+i*35,active=u->settings_row==(unsigned)i;
            menu_row(14,y,344,31,labels[i],sic[i],scol[i],active);
            if(i>=5)continue;
            if(i==0)snprintf(b,sizeof b,"%s",difficulty[u->difficulty]);
            else if(i==1)snprintf(b,sizeof b,"%u",u->round_length);
            else if(i==2)snprintf(b,sizeof b,"%s",variety[u->variety]);
            else snprintf(b,sizeof b,"%s",(i==3?u->sound:u->soundtrack)?"On":"Off");
            chip(358-26,y+8,b,active?0xfff1a8:0x24105c,active?GOLD:0x24105c,active?INK:GOLD);
        }
        footer("Wheel: choose   Centre: change");
    }else if(u->view==UI_SYNC_CONSENT){
        header("SYNC TRIVIA");
        panel(14,48,347,200);
        icon_badge(40,74,IC_CLOUD,0x2ec8ff);
        text_s(62,58,"Sync Music Trivia",WHITE,28,1,1);
        text_s(62,78,"Wi-Fi required for sync.",GOLD,28,1,0);
        static const char *lines[]={"Artist names: MusicBrainz","Artist IDs: Wikidata","No audio or file paths shared","Up to 25 lookups per service"};
        for(int i=0;i<4;i++){icon(30,112+i*30,i<2?IC_CHECK:IC_LOCK,i<2?0x5dfc8d:DIM,1);text_s(50,110+i*30,lines[i],i<2?WHITE:DIM,32,1,0);}
        menu_row(60,256,255,32,"Agree and sync",IC_CLOUD,0x2fd67b,1);
        footer("Centre: agree   Back: cancel");
    }else if(u->view==UI_SYNC_RUNNING){
        char b[64];unsigned n=atomic_load(&job->completed);
        header("SYNC TRIVIA");
        panel(20,60,335,170);
        big_badge(W/2,98,IC_CLOUD,0x2ec8ff);
        snprintf(b,sizeof b,"%u / 50",n);
        text_center(W/2,126,b,WHITE,2,1);
        rbox(40,172,295,14,7,0x1a0d48,0x1a0d48,256);
        if(n)rbox(40,172,(int)(295u*(n>50?50:n)/50)<14?14:(int)(295u*(n>50?50:n)/50),14,7,0x7fe9ff,0x2ec8ff,256);
        text_center(W/2,198,atomic_load(&job->cancel)?"Cancelling...":atomic_load(&job->connecting)?"Connecting to Wi-Fi...":"Downloading facts...",DIM,1,0);
        footer("Back: cancel");
    }else if(u->view==UI_SYNC_RESULT){
        header("SYNC TRIVIA");
        panel(20,60,335,170);
        big_badge(W/2,98,IC_CLOUD,0x2ec8ff);
        message_box(36,126,94,u->message,WHITE,303,4);
        footer("Centre: main menu");
    }else if(u->view==UI_QUESTION||u->view==UI_FEEDBACK){
        question_header(u);
        progress_pips(u);
        int art=u->question.kind==QZ_COVER;
        int typing=u->format>=QZ_SPELL&&u->format<=QZ_SCRAMBLE;
        question_card(u,52,62,3);
        if(art){
            shadow(12,120,112,112,6);
            rbox(9,117,118,118,6,WHITE,0xd8ccff,256);
            if(cover->state==2){
                for(int y=0;y<QZ_COVER_SIZE;y++)for(int x=0;x<QZ_COVER_SIZE;x++){
                    const uint8_t *rgb=cover->rgb+(y*QZ_COVER_SIZE+x)*3;
                    PX(12+x,120+y)=((uint32_t)rgb[0]<<16)|((uint32_t)rgb[1]<<8)|rgb[2];
                }
            }else{
                rbox(12,120,112,112,4,0x2e1b72,0x1f1050,256);
                icon(50,158,IC_IMAGE,FAINT,3);
                text_center(68,206,"Loading...",DIM,1,0);
            }
        }
        if(u->format==QZ_BOOLEAN)boolean_view(u);
        else if(typing)typing_view(u);
        else answer_tiles(u,art?132:10);
        if(u->view==UI_FEEDBACK)feedback_banner(u);
        else{
            timer_bar(u);
            if(!typing)footer(u->media_wait?"Loading the next question...":u->format==QZ_BOOLEAN?"Wheel: True / False   Centre: lock it in":qz_ui_hidden_choices(u)?"Listen up!  Wheel: choose  Centre: answer":"Wheel: choose   Centre: final answer!");
        }
    }else if(u->view==UI_HANDOFF){
        char b[64];
        header(u->multiplayer?"2 PLAYERS":"");
        uint32_t c=u->player?0x2ec8ff:0xff4fa3;
        icon(W/2-36+4,62+4,IC_PEOPLE,0x14042e,6);
        icon(W/2-36,62,IC_PEOPLE,c,6);
        snprintf(b,sizeof b,"PLAYER %u",u->player+1);
        text_center(W/2,150,b,WHITE,2,1);
        text_center(W/2,204,"Pass the Q2 - you're up!",GOLD,1,1);
        snprintf(b,sizeof b,"P1  %u   vs   %u  P2",u->player_points[0],u->player_points[1]);
        text_center(W/2,230,b,DIM,1,0);
        menu_row(80,256,215,32,"I'm ready!",IC_PLAY,c,1);
    }else if(u->view==UI_REVIEW){
        header("REVIEW");
        if(u->review_row>=u->history_count){
            icon(W/2-24,90,IC_TROPHY,GOLD,4);
            text_center(W/2,150,"No missed answers!",WHITE,2,1);
            text_center(W/2,190,"Flawless round.",GOLD,1,0);
        }else{
            unsigned i=u->review_row;char b[64];
            snprintf(b,sizeof b,"MISSED QUESTION %u",i+1);
            text_center(W/2,44,b,GOLD,1,1);
            shadow(10,64,355,72,12);
            rbox(10,64,355,72,12,0xffffff,0xe6ddff,256);
            wrap_mid(22,64,72,u->history[i].question.prompt,INK,331,3,18,1);
            rbox(10,146,355,56,12,BAD_T,BAD_B,256);
            icon(22,152,IC_CROSS,WHITE,1);text_s(40,151,"YOUR ANSWER",0xffe6ea,20,1,1);
            wrap_fx(22,170,u->history[i].response,WHITE,331,2,15,0,1);
            rbox(10,210,355,72,12,GOOD_T,GOOD_B,256);
            icon(22,216,IC_CHECK,WHITE,1);text_s(40,215,"CORRECT ANSWER",0xeafff2,20,1,1);
            wrap_fx(22,236,u->history[i].question.choices[u->history[i].question.correct],WHITE,331,2,17,1,1);
        }
        footer("Wheel: browse   Back: results");
    }else if(u->view==UI_RESULT){
        char b[64];
        if(u->multiplayer){
            header("2 PLAYERS");
            int tie=u->player_points[0]==u->player_points[1],win=u->player_points[1]>u->player_points[0];
            heading(46,tie?"IT'S A TIE!":win?"PLAYER 2 WINS!":"PLAYER 1 WINS!",GOLD);
            for(int p=0;p<2;p++){
                int x=14+p*179,lead=!tie&&p==win;
                uint32_t c=p?0x2ec8ff:0xff4fa3;
                if(lead)glow(x,86,168,92,14,GOLD);
                panel(x,86,168,92);
                if(lead)icon(x+130,94,IC_TROPHY,GOLD,2);
                snprintf(b,sizeof b,"P%u",p+1);text_fx(x+12,92,b,c,2);
                snprintf(b,sizeof b,"%u",u->player_points[p]);text_fx(x+12,128,b,WHITE,2);
                snprintf(b,sizeof b,"%u correct",u->player_correct[p]);text_s(x+90,136,b,DIM,12,1,0);
            }
        }else{
            unsigned pct=u->session.answered?100*u->session.correct/u->session.answered:0;
            unsigned earned=pct>=90?3:pct>=60?2:pct>=30?1:0;
            int over=u->survival&&!u->lives;
            header(u->survival?"SURVIVAL":u->daily?"DAILY":u->practice?"PRACTICE":u->mix?"QUICK PLAY":"RESULTS");
            heading(44,over?"GAME OVER!":earned==3?"AMAZING!":earned==2?"GREAT JOB!":earned==1?"NICE TRY!":"KEEP GOING!",GOLD);
            stars(W/2,72,earned);
            panel(14,134,171,40);panel(190,134,171,40);
            snprintf(b,sizeof b,"%u/%u",u->session.correct,u->session.answered);
            icon(24,148,IC_CHECK,0x5dfc8d,1);text_fx(44,137,b,WHITE,2);
            snprintf(b,sizeof b,"%u",u->session.score);
            icon(200,148,IC_STAR,GOLD,1);text_fx(220,137,b,WHITE,2);
            if(u->peak_streak>=2){snprintf(b,sizeof b,"Best streak: %u in a row",u->peak_streak);text_center(W/2,178,b,0xffc27a,1,0);}
        }
        const char *items[]={u->mix?"Home":"Main menu","Review missed answers","Replay as practice"};
        static const int ric[]={IC_BACK,IC_QUESTION,IC_PENCIL};
        static const uint32_t rcol[]={0x8a94b8,0xff4d6d,0x9b7bff};
        for(int i=0;i<3;i++)menu_row(14,198+i*33,344,28,items[i],ric[i],rcol[i],u->result_row==(unsigned)i);
    }else{
        header("OOPS");
        panel(20,60,335,170);
        big_badge(W/2,98,IC_QUESTION,0xff4d6d);
        message_box(36,126,94,u->message,WHITE,303,4);
        footer("Centre: main menu");
    }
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
    u->daily_kind=QZ_FACT; /* Built-in bank: same daily questions regardless of local files. */
    qz_daily_load(STATE_PATH,u);
}
/* Opt-in diagnostics: no periodic wakeups or SD writes during gameplay.
 * Create profile.enable in the app folder before launching to collect one summary.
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
    profile.enabled=access(q2_app_path("profile.enable"),F_OK)==0;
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
    FILE *out=fopen(q2_app_path("profile.log.tmp"),"w");
    if(!out)return;
    int n=fprintf(out,"elapsed_ms=%u\nself_cpu_us=%llu\nchild_cpu_us=%llu\nself_peak_rss_kib=%ld\nchild_peak_rss_kib=%ld\nredraws=%u\nmax_render_ms=%u\nmax_input_to_render_ms=%u\naudio_launches=%u\naudio_errors=%u\nmax_audio_request_to_launch_ms=%u\n",
        now_ms()-profile.start,cpu_us(&self)-cpu_us(&profile.self),
        cpu_us(&children)-cpu_us(&profile.children),self.ru_maxrss,children.ru_maxrss,
        profile.frames,profile.render_max,profile.input_max,profile.audio_starts,
        profile.audio_errors,profile.audio_launch_max);
    int err=fclose(out);
    if(n>=0&&!err)rename(q2_app_path("profile.log.tmp"),q2_app_path("profile.log"));
    else unlink(q2_app_path("profile.log.tmp"));
}

int main(void){
    profile_init();
    signal(SIGTERM,term);signal(SIGINT,term);signal(SIGPIPE,SIG_IGN);
    int fd=open("/dev/fb0",O_RDWR|O_CLOEXEC),input=-1,rc=1;
    if(fd<0){profile_finish();return 1;}
    struct fb_var_screeninfo v;struct fb_fix_screeninfo f;void *map=MAP_FAILED;
    qz_catalog *catalog=NULL;
    qz_audio audio;qz_audio_init(&audio);qz_cover cover={.fd=-1};qz_sync_job job;qz_sync_job_init(&job);qz_pack_job pack_job;qz_pack_job_init(&pack_job);
    if(ioctl(fd,FBIOGET_VSCREENINFO,&v)||ioctl(fd,FBIOGET_FSCREENINFO,&f))goto done;
    if(v.xres!=H||v.yres!=W||v.xoffset||v.bits_per_pixel!=32||v.red.offset!=16||v.green.offset!=8||v.blue.offset!=0||f.line_length%4||f.line_length<H*4||((uint64_t)v.yoffset+W)*f.line_length>f.smem_len)goto done;
    map=mmap(NULL,f.smem_len,PROT_READ|PROT_WRITE,MAP_SHARED,fd,0);if(map==MAP_FAILED)goto done;
    screen_stride=f.line_length/4;screen_map=map;screen_fd=fd;screen_var=v;screen_original=(int)v.yoffset;
    if(v.yres_virtual>=2*W&&(uint64_t)2*W*f.line_length<=f.smem_len&&(v.yoffset==0||v.yoffset==W))screen_back=v.yoffset?0:W;
    fb=backbuf;stride=H;bg_init();
    input=socket(AF_UNIX,SOCK_DGRAM|SOCK_CLOEXEC,0);if(input<0)goto done;
    struct sockaddr_un addr={.sun_family=AF_UNIX};strcpy(addr.sun_path,SOCK);unlink(SOCK);
    if(bind(input,(struct sockaddr *)&addr,sizeof addr))goto done;
    title_screen(1);
    qz_catalog_open(&catalog,"/mnt/data/database.db");
    qz_ui u;qz_ui_init(&u,catalog,(uint64_t)time(NULL));u.view=UI_HOME;
    qz_settings_load(STATE_PATH,&u);
    unsigned saved_slot=qz_pack_slot_load(PACK_DIR);
    if(saved_slot){char path[256];if(!qz_pack_slot_path(path,sizeof path,PACK_DIR,saved_slot)&&!qz_pack_validate(path,NULL)&&!setenv("QUIIZ_PACK",path,1))u.active_pack=saved_slot;}
    u.pack_slot=u.active_pack;
    struct pollfd p={.fd=input,.events=POLLIN};
    int title=1;title_screen(0);
    uint64_t audio_id=0,cover_id=0;int audio_active=0,cover_active=0;unsigned cover_skips=0;unsigned tick_second=0;uint64_t tick_id=0;
    while(!stop&&!u.quit){
        qz_view previous=u.view;unsigned old_pack_slot=u.pack_slot;unsigned old_result_row=u.result_row,old_review_row=u.review_row;
        int old_audio=audio.state,old_clip=atomic_load(&audio.clip_state),old_cover=cover.state;unsigned old_selected=u.selected,old_keyboard=u.keyboard,old_typed_len=u.typed_len,old_cursor=u.cursor;uint64_t old_question=u.question.id;
        unsigned old_progress=atomic_load(&job.completed),old_download=u.download_bytes;
        unsigned old_elapsed=u.elapsed;int old_sync_cancel=atomic_load(&job.cancel);
        int old_validating=u.download_validating,old_cancel=u.download_cancel,old_connecting=u.download_connecting,old_sync_connecting=atomic_load(&job.connecting);
        unsigned old_d=u.difficulty,old_n=u.round_length,old_v=u.variety,old_sound=u.sound,old_track=u.soundtrack;
        int ready=poll(&p,1,((audio.state==1||audio.state==2)||(u.view==UI_FEEDBACK&&now_ms()-u.feedback_at<500)||u.view==UI_SYNC_RUNNING||u.view==UI_PACK_DOWNLOAD||(u.view==UI_QUESTION&&(!u.practice||u.media_wait)))?100:-1);
        if(ready<0){if(errno==EINTR)continue;break;}
        unsigned input_at=profile.enabled&&ready>0?now_ms():0;
        /* Reap a failed decoder before accepting an answer or timing out. */
        int audio_skipped=0;
        if(!title&&audio_active&&u.view==UI_QUESTION&&u.question.audio_path[0]&&audio_id==u.question.id){
            unsigned now=now_ms();qz_audio_tick(&audio,now);
            if(audio.state<0||atomic_load(&audio.clip_state)<0){
                if(profile.enabled)profile.audio_errors++;
                qz_audio_clip_stop(&audio);audio_active=0;qz_ui_skip(&u,now);audio_skipped=1;
            }
        }
        if(ready>0){if(!(p.revents&POLLIN))break;char msg[64];ssize_t n=recv(input,msg,sizeof msg-1,0);if(n>0){msg[n]=0;if(title){int key;char extra;if(sscanf(msg,"k u %d %c",&key,&extra)==1&&msg[0]=='k'){if(key==218){title=0;}else if(key==170)u.quit=1;}}else if(audio_skipped){if(!strcmp(msg,"k u 170"))qz_ui_input(&u,msg,now_ms());}else if(!strncmp(msg,"v ",2)){int level;char arg[8],extra;if(sscanf(msg,"v %d %7s %c",&level,arg,&extra)==2)qz_audio_volume(&audio,arg);}
            else if(u.view==UI_PACK_DOWNLOAD){if(!strcmp(msg,"k u 170"))qz_pack_job_cancel(&pack_job);}
            else if(u.view==UI_SYNC_RUNNING){if(!strcmp(msg,"k u 170"))qz_sync_job_cancel(&job);}
            else if(!strcmp(msg,"k u 171")&&u.view==UI_QUESTION&&u.question.audio_path[0]){qz_audio_clip(&audio,u.question.audio_path,u.question.audio_offset,now_ms());}
            else if(!(u.view==UI_QUESTION&&u.kind==QZ_COVER&&cover.state!=2&&!strcmp(msg,"k u 218")))qz_ui_input(&u,msg,now_ms());}}
        if(!title&&!u.quit){
            unsigned now=now_ms();
            if(u.view==UI_SYNC_RUNNING){
                int start=job.running?0:qz_sync_job_start(&job);
                if(start){strcpy(u.message,start==-2?"Offline. Play local quizzes. Connect Wi-Fi to sync.":"Could not start sync.");u.view=UI_SYNC_RESULT;}
                else if(qz_sync_job_poll(&job)){
                    int result=atomic_load(&job.result);
                    if(!result)strcpy(u.message,"Sync complete. Play Music Trivia.");
                    else if(result==1)strcpy(u.message,"Cancelled. Saved facts kept.");
                    else if(result==-2)strcpy(u.message,"Wi-Fi unavailable. Check network settings.");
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
                    qz_audio_clip(&audio,u.question.audio_path,u.question.audio_offset,now);
                }
                qz_audio_tick(&audio,now);
                int clip=atomic_load(&audio.clip_state);
                if(clip==2||clip==3)qz_ui_media_ready(&u,now);
                if(audio.state<0||clip<0){
                    if(profile.enabled)profile.audio_errors++;
                    qz_audio_clip_stop(&audio);audio_active=0;qz_ui_skip(&u,now);
                }
            }else if(audio_active){qz_audio_clip_stop(&audio);audio_active=0;}
            /* A round holds the sound from its first question to leaving the
             * results, so cues play at once over one open stream; menus
             * leave it to the music. */
            int in_round=u.view==UI_QUESTION||u.view==UI_FEEDBACK||u.view==UI_HANDOFF||u.view==UI_RESULT||u.view==UI_REVIEW;
            if(!in_round){if(audio.state!=0)qz_audio_stop(&audio);audio_active=0;}
            else{
                if((u.sound||u.soundtrack)&&audio.state==0)qz_audio_hold(&audio,now);
                if(audio.state==1||audio.state==2)qz_audio_tick(&audio,now);
            }
            if(u.view==UI_QUESTION&&u.question.id!=tick_id){tick_id=u.question.id;tick_second=0;}
            if(u.view==UI_QUESTION&&previous!=UI_QUESTION){tick_id=u.question.id;tick_second=0;}
            /* Music questions always take precedence; never play the theme over a clip. */
            int clip_q=u.question.audio_path[0]!=0;
            int last3=u.view==UI_QUESTION&&!u.practice&&!u.media_wait&&u.elapsed<u.duration&&u.duration-u.elapsed<=3000;
            int theme_ok=u.soundtrack&&u.view==UI_QUESTION&&!clip_q&&!u.media_wait&&!(u.sound&&last3);
            qz_audio_theme(&audio,theme_ok);
            if(u.sound&&u.view==UI_QUESTION&&previous!=UI_QUESTION&&u.count==1&&!clip_q&&!u.replay)qz_audio_cue(&audio,QZ_CUE_START,now);
            if(u.sound&&last3){
                unsigned left=(u.duration-u.elapsed+999)/1000;
                if(left>0&&left<=3&&left!=tick_second){tick_second=left;qz_audio_cue(&audio,QZ_CUE_TICK,now);}
            }
            if(previous!=UI_FEEDBACK&&u.view==UI_FEEDBACK&&u.sound)
                qz_audio_cue(&audio,!strcmp(u.message,"Correct!")?(u.session.streak>=3&&u.session.streak%3==0?QZ_CUE_STREAK:QZ_CUE_RIGHT):!strcmp(u.message,"Time is up!")?QZ_CUE_TIMEOUT:QZ_CUE_WRONG,now);
            if(previous!=UI_HANDOFF&&u.view==UI_HANDOFF&&u.sound)qz_audio_cue(&audio,QZ_CUE_HANDOFF,now);
            if(previous!=UI_RESULT&&previous!=UI_REVIEW&&u.view==UI_RESULT&&u.sound)
                qz_audio_cue(&audio,u.survival&&!u.lives?QZ_CUE_GAMEOVER:u.session.answered&&u.session.correct==u.session.answered?QZ_CUE_PERFECT:QZ_CUE_FINISH,now);
            /* Wheel clicks and key presses within a screen of the round. */
            if(u.sound&&in_round&&previous==u.view&&old_question==u.question.id){
                if(u.view==UI_QUESTION&&(old_typed_len!=u.typed_len||old_cursor!=u.cursor))qz_audio_cue(&audio,QZ_CUE_KEY,now);
                else if((u.view==UI_QUESTION&&(old_selected!=u.selected||old_keyboard!=u.keyboard))||
                        (u.view==UI_RESULT&&old_result_row!=u.result_row)||(u.view==UI_REVIEW&&old_review_row!=u.review_row))
                    qz_audio_cue(&audio,QZ_CUE_CLICK,now);
            }
            if(u.view==UI_PACK_DOWNLOAD){
                int start=pack_job.running?0:qz_pack_job_start(&pack_job);
                if(start){strcpy(u.message,start==-2?"Offline. Connect Wi-Fi to download.":"Could not start download.");u.view=UI_PACK_RESULT;}
                else if(qz_pack_job_poll(&pack_job)){
                    int result=atomic_load(&pack_job.result);
                    strcpy(u.message,result==0?"Entertainment pack installed.":result==1?"Cancelled. Existing pack kept.":result==2?"Installed pack is up to date.":result==-2?"Wi-Fi unavailable. Check network settings.":result==-3?"Checksum mismatch. Existing pack kept.":result==404?"Official pack not published yet.":"Download failed. Check Wi-Fi and clock. Existing pack kept.");
                    u.view=UI_PACK_RESULT;
                }else{
                    u.download_bytes=atomic_load(&pack_job.bytes);u.download_validating=atomic_load(&pack_job.validating);u.download_cancel=atomic_load(&pack_job.cancel);u.download_connecting=atomic_load(&pack_job.connecting);
                }
            }
            if(u.view==UI_PACK_WORK){
                audio_ui=atomic_load(&audio.clip_state);render(&u,&cover,&job);present();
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
            if(old_d!=u.difficulty||old_n!=u.round_length||old_v!=u.variety||old_sound!=u.sound||old_track!=u.soundtrack)qz_settings_save(STATE_PATH,&u);
            if(previous!=UI_DAILY&&u.view==UI_DAILY)daily_prepare(&u);
            if(previous!=UI_RESULT&&previous!=UI_REVIEW&&u.view==UI_RESULT){
                if(u.daily){if(qz_daily_save(STATE_PATH,&u))strcpy(u.message,"Could not save daily result.");}
                else if(u.survival)qz_survival_save(STATE_PATH,&u);
                else qz_record_save(STATE_PATH,&u);
            }
            int redraw=audio_skipped||(u.view==UI_QUESTION&&old_question!=u.question.id)||old_result_row!=u.result_row||old_review_row!=u.review_row||ready>0||previous!=u.view||old_audio!=audio.state||old_clip!=atomic_load(&audio.clip_state)||old_cover!=cover.state||
                (u.view==UI_QUESTION&&!u.practice&&u.duration&&((uint64_t)old_elapsed*290/u.duration!=(uint64_t)u.elapsed*290/u.duration||old_elapsed/1000!=u.elapsed/1000))||
                (u.view==UI_FEEDBACK&&now-u.feedback_at<600)||
                (u.view==UI_SYNC_RUNNING&&(old_progress!=atomic_load(&job.completed)||old_sync_cancel!=atomic_load(&job.cancel)||old_sync_connecting!=atomic_load(&job.connecting)))||
                (u.view==UI_PACK_DOWNLOAD&&(old_download!=u.download_bytes||old_validating!=u.download_validating||old_cancel!=u.download_cancel||old_connecting!=u.download_connecting));
            unsigned render_at=profile.enabled&&redraw?now_ms():0;
            if(redraw){audio_ui=atomic_load(&audio.clip_state);render(&u,&cover,&job);present();}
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
    if(map!=MAP_FAILED){
        if(screen_back>=0){screen_var.yoffset=(unsigned)screen_original;ioctl(fd,FBIOPAN_DISPLAY,&screen_var);}
        munmap(map,f.smem_len);
    }
    close(fd);if(font_map!=MAP_FAILED)munmap(font_map,font_len);profile_finish();return rc;
}
