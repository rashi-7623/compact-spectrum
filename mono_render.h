#pragma once
// Native-only adaptive monochrome paint. The source color mapping is
// unchanged: only committed Mono (local or shared) uses this display path.
// A pre-meter tile cache samples authorized app-owned pixels, not desktop.
#include "contrast.h"
enum { MONO_COLS=16,MONO_ROWS=9,MONO_TILES=MONO_COLS*MONO_ROWS };
typedef struct {
    E2Memo memo[MONO_TILES];
    E2Choice choice[MONO_TILES];
    uint64_t source,frame,epoch;
    int x,y,w,h,light,darkness,opacity,globalAlpha,mode,enabled,anyHalo,valid;
} MonoTiles;
static MonoTiles monoTiles[MODE_COUNT];
static E2Luma monoLuma;
static int monoLumaReady,monoFrameActive;
static uint32_t monoEpoch;
static E2Rgb pixelRgb(uint32_t p){return (E2Rgb){(p>>16)&255,(p>>8)&255,p&255};}
static uint32_t monoPixel(E2Rgb c){return ((uint32_t)c.r<<16)|((uint32_t)c.g<<8)|c.b;}
static void monoDisable(int meter){monoTiles[meter].enabled=monoTiles[meter].valid=0;}
static int monoApplicable(int meter){
    return meter==LEVELS||((meter==STEREO||meter==SCOPE)&&effectivePalette(work.paint[meter])==MONO&&
           !gradientPreviewApplies(meter,work.paint[meter]));
}
static void monoPrepare(int meter,int x,int y,int w,int h,E2Backdrop mode,
                       uint64_t source,uint64_t frame,int darkness,int opacity,int globalAlpha){
    MonoTiles *c=&monoTiles[meter];
    if(!monoApplicable(meter)||mode==E2_THEME_ONLY||w<1||h<1){monoDisable(meter);return;}
    if(!monoLumaReady){e2_init_luma(&monoLuma);monoLumaReady=1;}
    int changed=!c->valid||c->source!=source||c->x!=x||c->y!=y||c->w!=w||c->h!=h||
        c->mode!=(int)mode||c->light!=opt.light||c->darkness!=darkness||c->opacity!=opacity||c->globalAlpha!=globalAlpha;
    if(changed)c->epoch=++monoEpoch;
    if(!changed&&c->frame==frame){c->enabled=1;return;}
    c->source=source;c->frame=frame;c->x=x;c->y=y;c->w=w;c->h=h;
    c->mode=mode;c->light=opt.light;c->darkness=darkness;c->opacity=opacity;c->globalAlpha=globalAlpha;
    c->valid=c->enabled=1;c->anyHalo=0;
    for(int ty=0;ty<MONO_ROWS;ty++)for(int tx=0;tx<MONO_COLS;tx++){
        int i=ty*MONO_COLS+tx;E2Rgb samples[E2_MAX_SAMPLES];size_t n=0;
        if(mode==E2_SAMPLE_KNOWN){
            int l=x+tx*w/MONO_COLS,r=x+(tx+1)*w/MONO_COLS;
            int t=y+ty*h/MONO_ROWS,b=y+(ty+1)*h/MONO_ROWS;
            // Empty small cells get their nearest valid pixel. Sampling
            // is before any meter/grid/label and only when background changes.
            for(int j=0;j<3;j++)for(int k=0;k<3;k++){
                int sx=min(x+w-1,l+((2*k+1)*max(1,r-l))/6);
                int sy=min(y+h-1,t+((2*j+1)*max(1,b-t))/6);
                samples[n++]=pixelRgb(plot.data[(size_t)sy*plot.stride+sx]);
            }
        }
        c->choice[i]=e2_choose(&monoLuma,mode,opt.light,samples,n,255,c->epoch,&c->memo[i]);
        c->anyHalo|=c->choice[i].draw_halo;
    }
}
static inline const E2Choice *monoChoiceAt(const MonoTiles *c,int x,int y){
    int tx=max(0,min(MONO_COLS-1,((x-c->x+1)*MONO_COLS-1)/c->w));
    int ty=max(0,min(MONO_ROWS-1,((y-c->y+1)*MONO_ROWS-1)/c->h));
    return &c->choice[ty*MONO_COLS+tx];
}
static inline int monoInside(const MonoTiles *c,int x,int y){
    return x>=c->x&&x<c->x+c->w&&y>=c->y&&y<c->y+c->h;
}
static inline void monoSoft(const MonoTiles *c,int x,int y,uint32_t ink,int alpha){
    if(monoInside(c,x,y))plotSoft(x,y,ink,alpha);
}
static void monoLinePixel(const MonoTiles *c,int x,int y,int coverage,int halo){
    if(coverage<=0||!monoInside(c,x,y))return;
    const E2Choice *q=monoChoiceAt(c,x,y);
    if(halo){
        if(!e2_halo_pixel(*q,(uint8_t)min(255,coverage)))return;
        uint32_t ink=monoPixel(q->halo);
        monoSoft(c,x-1,y,ink,coverage);monoSoft(c,x+1,y,ink,coverage);
        monoSoft(c,x,y-1,ink,coverage);monoSoft(c,x,y+1,ink,coverage);
    }else monoSoft(c,x,y,monoPixel(q->core),coverage);
}
// Same subpixel and integer geometry as plotStroke thickness1. Halos
// precede cores so the outline does not cover the traced line.
static void monoStrokePass(const MonoTiles *c,const Vertex *points,int count,int halo){
    for(int i=1;i<count;i++){
        int x=points[i-1].x,y=points[i-1].y,b=points[i].x,d=points[i].y;
        if(x!=b&&y!=d){
            int steep=abs(d-y)>abs(b-x),major=steep?y:x,minor=steep?x:y;
            int dist=(steep?d:b)-major,pixels=abs(dist),step=dist<0?-1:1;
            int rise=(((steep?b:d)-minor)*256)/pixels;
            for(int j=0;j<pixels;j++){
                int u=major+j*step,sub=minor*256+j*rise,v=sub/256,f=sub-v*256;
                if(f<0){v--;f+=256;}
                monoLinePixel(c,steep?v:u,steep?u:v,256-f,halo);
                monoLinePixel(c,steep?v+1:u,steep?u:v+1,f,halo);
            }
            continue;
        }
        int dx=abs(b-x),dy=-abs(d-y),sx=x<b?1:-1,sy=y<d?1:-1,error=dx+dy;
        for(;;){
            monoLinePixel(c,x,y,256,halo);
            if(x==b&&y==d)break;
            int e=error*2;if(e>=dy){error+=dy;x+=sx;}if(e<=dx){error+=dx;y+=sy;}
        }
    }
}
typedef struct {int x,y,size;unsigned alpha;} MonoDot;
static void monoDotHalo(const MonoTiles *c,MonoDot p){
    if(!monoInside(c,p.x+p.size/2,p.y+p.size/2))return;
    const E2Choice *q=monoChoiceAt(c,p.x+p.size/2,p.y+p.size/2);
    if(!e2_halo_pixel(*q,(uint8_t)p.alpha))return;
    uint32_t ink=monoPixel(q->halo);
    for(int x=p.x;x<p.x+p.size;x++){
        monoSoft(c,x,p.y-1,ink,p.alpha);monoSoft(c,x,p.y+p.size,ink,p.alpha);
    }
    for(int y=p.y;y<p.y+p.size;y++){
        monoSoft(c,p.x-1,y,ink,p.alpha);monoSoft(c,p.x+p.size,y,ink,p.alpha);
    }
}
static void monoDotCore(const MonoTiles *c,MonoDot p){
    for(int y=max(c->y,p.y);y<min(c->y+c->h,p.y+p.size);y++)for(int x=max(c->x,p.x);x<min(c->x+c->w,p.x+p.size);x++){
        uint32_t *out=plot.data+(size_t)y*plot.stride+x;
        uint32_t ink=monoPixel(monoChoiceAt(c,x,y)->core);
        if(transparentPlotPixel(*out)){if(p.alpha>=32)*out=solidPlotPixel(tint(ink,p.alpha));}
        else *out=solidPlotPixel(tint(ink,p.alpha)+tint(*out,256-p.alpha));
    }
}
