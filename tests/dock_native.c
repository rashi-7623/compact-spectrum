// Native geometry/gesture checks with hidden windows and local capture emulation.
// No actual mouse, endpoint, keyboard, OS setting or existing profile is used.
#define _WIN32_WINNT 0x0A00
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
static HWND localCapture;
static HWND WINAPI testSetCapture(HWND h){HWND was=localCapture;localCapture=h;return was;}
static HWND WINAPI testGetCapture(void){return localCapture;}
static BOOL WINAPI testReleaseCapture(void){localCapture=NULL;return TRUE;}
#define SetCapture testSetCapture
#define GetCapture testGetCapture
#define ReleaseCapture testReleaseCapture
#define COMPACT_UI_TEST
#include "../windows.c"
#undef SetCapture
#undef GetCapture
#undef ReleaseCapture
static int checks,bad;
static void ck(const char *s,int ok){printf("%s %s\n",ok?"PASS":"FAIL",s);checks++;bad+=!ok;}
static void fixture(int shape,int count,int w,int h,double factor){
    if(window)DestroyWindow(window);
    window=CreateWindowW(L"STATIC",L"Hidden dock fixture",WS_POPUP,0,0,w,h,NULL,NULL,NULL,NULL);
    dpi=factor;opt=defaults;opt.zoom=100;fonts();
    work=INITIAL_WORKSPACE;layout=(Arrangement){.shape=shape};
    mode=SPECTRUM;options=standard;opt.meters=0;meterCount=count;
    for(int i=0;i<count;i++)meterList[i]=i;
    commitOrder();dropLegacyDock();dockOpaque=dockPersist=0;locked=pressed=dirty=0;
    showHandle=expanded=keyboardTools=snapGrid=0;localCapture=NULL;
    arrange(w,h);
}
static POINT center(DTRect r){return (POINT){(r.l+r.r)/2,(r.t+r.b)/2};}
static void msg(UINT m,POINT p){proc(window,m,0,MAKELPARAM(p.x,p.y));}
static POINT body(int id){
    DTRect r=dockGeom.pane[id];
    POINT p=center(r);
    for(int y=r.b-px(7);y>=r.t+px(5);y-=max(1,px(3))){
        p.y=y;
        if(p.x>px(5)&&p.x<dockGeom.area.r-px(5)&&p.y>px(5)&&p.y<dockGeom.area.b-px(5)
           &&dividerAt(p)<0&&!captionAt(p,dockGeom.area.b)&&action(p.x,p.y,dockGeom.area.r)<0)return p;
    }
    return (POINT){-1,-1};
}
static int goodGeom(void){
    int64_t sum=0;
    DTRect a=dockGeom.area;
    if(dockGeom.count!=meterCount||dockGeom.mask!=dockTree.active||dividerCount!=meterCount-1)return 0;
    for(int i=0;i<meterCount;i++){
        int id=meterList[i];DTRect r=dockGeom.pane[id],p=dockGeom.plot[id];
        if(!dt_contains(a,r)||!dt_contains(r,p)||dt_w(p)<1||dt_h(p)<1)return 0;
        if(id==LEVELS&&dt_w(p)>px(128))return 0;
        if(id==STEREO&&(dt_w(p)>px(280)||dt_w(p)>2*dt_h(r)))return 0;
        for(int j=0;j<i;j++)if(dt_overlap(r,dockGeom.pane[meterList[j]]))return 0;
        POINT c=center(r);if(paneAt(c)!=i)return 0;
        sum+=(int64_t)dt_w(r)*dt_h(r);
    }
    return sum==(int64_t)dt_w(a)*dt_h(a);
}
static int findZone(int zone,int *id,POINT *from,POINT *to){
    DTRect a=dockGeom.area;
    for(int i=0;i<meterCount;i++){
        int who=meterList[i];POINT start=body(who);if(start.x<0)continue;
        for(int y=2;y<a.b;y+=3)for(int x=2;x<a.r;x+=3){
            if(abs(x-start.x)<px(6)&&abs(y-start.y)<px(6))continue;
            DTDrop d;DTVPlan plan;
            if(dt_pick_drop(&dockGeom,who,x,y,&d)==DT_OK&&d.zone==zone&&
               dtv_preview_drop(&dockTree,d,a,dockScale(),&plan)==DT_OK){
                *id=who;*from=start;*to=(POINT){x,y};return 1;
            }
        }
    }return 0;
}
static void gestures(void){
    for(int z=DT_ZONE_CENTER;z<=DT_SEAM;z++){
        fixture(TILES,5,1000,400,1);
        POINT from={0},to={0};int id=-1;
        int found=findZone(z,&id,&from,&to);
        ck("Native all ten zone: reachable valid pointer target",found);
        if(!found)continue;
        DTVState before=dockTree;
        DTLayout geomBefore=dockGeom;
        animationMode=1;
        msg(WM_LBUTTONDOWN,from);msg(WM_MOUSEMOVE,to);
        ck("Preview is exact and source is immutable",dragPlanValid&&dragZone==z&&dtv_equal(&before,&dockTree));
        DTVState expected=dragPlan.next;
        DTLayout expectedGeom=dragPlan.geom;
        msg(WM_LBUTTONUP,to);arrange(1000,400);
        ck("Mouse release commits exact preview once",dtv_equal(&dockTree,&expected)&&!dragGesture&&!pressed&&dirty&&
           !memcmp(dockGeom.pane,expectedGeom.pane,sizeof dockGeom.pane)&&goodGeom());
        ck("Short animation tracks moved boxes without changing final hit geometry",
           goodGeom()&&(memcmp(geomBefore.pane,expectedGeom.pane,sizeof geomBefore.pane)?
               dockMotionID==id&&dockMotionMask:dockMotionID<0));
        // Three cancellation routes after a valid preview.
        for(int reason=0;reason<3;reason++){
            fixture(TILES,5,1000,400,1);findZone(z,&id,&from,&to);before=dockTree;
            msg(WM_LBUTTONDOWN,from);msg(WM_MOUSEMOVE,to);
            if(reason==0)proc(window,WM_KEYDOWN,VK_ESCAPE,0);
            if(reason==1){localCapture=NULL;proc(window,WM_CAPTURECHANGED,0,0);}
            if(reason==2)proc(window,WM_CANCELMODE,0,0);
            msg(WM_LBUTTONUP,to);arrange(1000,400);
            ck("Escape/capture loss/cancel mode discards draft",dtv_equal(&before,&dockTree)&&!dirty&&!dragGesture&&goodGeom());
        }
    }
    fixture(ACROSS,2,1000,400,1);
    POINT from=body(SPECTRUM),to={-12,-12};
    DTVState before=dockTree;
    msg(WM_LBUTTONDOWN,from);msg(WM_MOUSEMOVE,to);
    ck("Outside target rejected",dragRejected&&!dragPlanValid);
    msg(WM_LBUTTONUP,to);ck("Invalid release does not change layout",!dirty&&dtv_equal(&before,&dockTree));
    fixture(TILES,5,1000,400,1);
    int id;findZone(DT_ZONE_CENTER,&id,&from,&to);
    before=dockTree;
    animationMode=0;systemMotion=FALSE;
    msg(WM_LBUTTONDOWN,from);msg(WM_MOUSEMOVE,to);msg(WM_LBUTTONUP,to);
    ck("Reduced motion: immediate final geometry with no animation",!dtv_equal(&before,&dockTree)&&dockMotionID<0);
    animationMode=1;
}
static void dividerGesture(void){
    fixture(ACROSS,2,1000,300,1);
    layout.horizontal[0]=430;dropLegacyDock();arrange(1000,300);
    ck("Legacy x430 imported exactly",dockGeom.pane[SPECTRUM].r==430);
    DTVState before=dockTree;
    DTDivider d=dockGeom.divider[0];POINT a={d.at,180},b={d.at+70,180};
    msg(WM_LBUTTONDOWN,a);msg(WM_MOUSEMOVE,b);arrange(1000,300);
    ck("Live divider draft follows pointer, old ratio not saved",pressed==3&&dragPlanValid&&
       dockGeom.pane[SPECTRUM].r==500&&dtv_equal(&before,&dockTree)&&!dirty);
    msg(WM_LBUTTONUP,b);arrange(1000,300);
    ck("Divider release commits x500",dockGeom.pane[SPECTRUM].r==500&&!dtv_equal(&before,&dockTree)&&dirty);
    before=dockTree;dirty=0;
    DTRect exact=dockGeom.pane[SPECTRUM];
    flipMeter(SPECTROGRAM);arrange(1000,300);flipMeter(SPECTROGRAM);arrange(1000,300);
    ck("Add/remove restores exact manually adjusted width",dt_same_rect(exact,dockGeom.pane[SPECTRUM]));
    flipMeter(WAVEFORM);arrange(1000,300);flipMeter(WAVEFORM);arrange(1000,300);
    ck("Hide/restore known leaf returns to same width",dt_same_rect(exact,dockGeom.pane[SPECTRUM]));
    DTVState state=dockTree;dirty=0;
    d=dockGeom.divider[0];a=(POINT){d.at,180};b=(POINT){d.at-60,180};
    msg(WM_LBUTTONDOWN,a);msg(WM_MOUSEMOVE,b);proc(window,WM_KEYDOWN,VK_ESCAPE,0);msg(WM_LBUTTONUP,b);arrange(1000,300);
    ck("Divider Escape restores exact original geometry",!dirty&&dtv_equal(&state,&dockTree)&&dt_same_rect(exact,dockGeom.pane[SPECTRUM]));
    msg(WM_LBUTTONDOWN,a);msg(WM_MOUSEMOVE,b);
    SetWindowPos(window,NULL,0,0,900,300,SWP_NOMOVE|SWP_NOZORDER|SWP_NOACTIVATE);
    proc(window,WM_SIZE,SIZE_RESTORED,MAKELPARAM(900,300));dirty=0;
    msg(WM_MOUSEMOVE,b);msg(WM_LBUTTONUP,b);arrange(900,300);
    ck("Resize invalidates old captured plan and cannot apply stale ratios",!dirty&&dtv_equal(&state,&dockTree));
    fixture(ACROSS,2,1000,300,1); // Existing shortcut contract, including previously hidden or new primaries.
    shortcutMode(WAVEFORM);arrange(1000,300);ck("Existing active shortcut swaps primary",mode==WAVEFORM&&meterCount==2);
    shortcutMode(SPECTROGRAM);arrange(1000,300);ck("New shortcut takes primary home without duplicates",mode==SPECTROGRAM&&meterCount==2&&!showing(WAVEFORM));
    flipMeter(WAVEFORM);arrange(1000,300);flipMeter(WAVEFORM);arrange(1000,300);
    shortcutMode(WAVEFORM);arrange(1000,300);ck("Known hidden shortcut restores primary home",mode==WAVEFORM&&meterCount==2&&!showing(SPECTROGRAM));
}
static void matrix(void){
    for(int shape=0;shape<3;shape++)for(int sc=2;sc<=4;sc++)for(int width=265;width<=600;width+=335)
        for(int height=104;height<=128;height+=12){
            double f=sc*.5;
            fixture(shape,8,(int)round(width*f),(int)round(height*f),f);
            ck("Native 8-pane compact layout partitions and caps plot bounds",goodGeom());
            DTVState base=dockTree;DTLayout g=dockGeom;
            for(int id=0;id<8;id++){
                flipMeter(id);arrange(dockArea().r,dockArea().b);
                flipMeter(id);arrange(dockArea().r,dockArea().b);
                ck("All-cap and mixed compact toggles restore exact geometry",dtv_equal(&base,&dockTree)&&
                   !memcmp(g.pane,dockGeom.pane,sizeof g.pane)&&goodGeom());
            }
        }
}
static void cappedReadout(void){
    for(int sc=2;sc<=4;sc++){
        double f=sc*.5;fixture(ACROSS,1,(int)round(800*f),(int)round(280*f),f);
        mode=LEVELS;options=standard;opt.meters=1;dropLegacyDock();arrange(dockArea().r,dockArea().b);
        RECT p=nativePlotRect(0,dockArea().r);
        HDC h=CreateCompatibleDC(NULL);HGDIOBJ old=SelectObject(h,axis);SIZE text;
        GetTextExtentPoint32A(h,"L -120 dBFS",11,&text);
        SelectObject(h,old);DeleteDC(h);
        printf("RMS cap diagnostics scale %.1f plot %ld text %ld\n",f,p.right-p.left,text.cx);
        ck("Capped RMS pair still fits calibrated full dBFS readout",
           p.right-p.left>=px(122)&&2*text.cx<=p.right-p.left);
        opt.labels=1;static uint32_t pixels[400*600];
        int w=p.right-p.left,he=p.bottom-p.top;
        plot=(Plot){.data=pixels,.stride=400,.right=w,.bottom=he};
        activePaint=LEVELS;resetGraph=1;
        drawLevels(0,0,w,he,rgb8(29,29,29),(double[]){.5,.25},(double[]){.25,.125});
        ck("Actual capped RMS labels are measured dBFS not visual gain",
           plot.captions==2&&!strcmp(plot.labels[0].text,"L -12 dBFS")&&!strcmp(plot.labels[1].text,"R -18 dBFS"));
        activePaint=MODE_COUNT;plot=(Plot){0};
    }
}
static unsigned rng=426;
static unsigned rr(void){rng=rng*1664525u+1013904223u;return rng;}
static int actualClient(POINT q){
    if(action(q.x,q.y,dockGeom.area.r)>=0)return 0;
    POINT screen=q;ClientToScreen(window,&screen);
    return proc(window,WM_NCHITTEST,0,MAKELPARAM(screen.x,screen.y))==HTCLIENT;
}
static int actualRoutes(void){
    for(int i=0;i<meterCount;i++){
        RECT a=panes[i];int hit=0;
        for(int y=a.bottom-1;y>=a.top&&!hit;y--)for(int x=a.left;x<a.right&&!hit;x++){
            POINT p={x,y};
            hit=chromeClear(x,y,dockChromeCompact)&&paneAt(p)==i&&dividerAt(p)<0&&actualClient(p);
        }
        if(!hit)return 0;
    }
    for(int i=0;i<dividerCount;i++){
        RECT a=dividers[i].strip;int hit=0;
        for(int y=a.bottom-1;y>=a.top&&!hit;y--)for(int x=a.left;x<a.right&&!hit;x++){
            POINT p={x,y};
            hit=chromeClear(x,y,dockChromeCompact)&&dividerAt(p)==i&&actualClient(p);
        }
        if(!hit)return 0;
    }
    return 1;
}
static void customStress(void){
    int collapsed=0,total=0,entrances=0,grips=0,compactEdits=0;
    for(int sc=2;sc<=4;sc++){
        double f=sc*.5;rng=426;
        for(int seed=0;seed<40;seed++){
            int w=(int)round(1000*f),h=(int)round(500*f);
            fixture(seed%3,8,w,h,f);
            for(int i=0;i<20;i++){
                DTVPlan p;int source=rr()%8,target=rr()%8,zone=rr()%9;
                if(dtv_preview_drop(&dockTree,(DTDrop){source,target,zone,-1,0},dockArea(),dockScale(),&p)==DT_OK){
                    dockAccept(&p,source);arrange(w,h);
                }
            }
            DTVState original=dockTree;DTLayout large=dockGeom;dirty=0;
            for(int width=265;width<=600;width+=335){
                int sw=(int)round(width*f),sh=(int)round(104*f);
                SetWindowPos(window,NULL,0,0,sw,sh,SWP_NOZORDER|SWP_NOMOVE|SWP_NOACTIVATE);
                arrange(sw,sh);total++;
                ck("Custom resized tree: all eight actual HTCLIENT bodies and seven dividers",
                   goodGeom()&&actualRoutes()&&dtv_equal(&original,&dockTree)&&!dirty);
                if(dockChromeCompact){
                    collapsed++;
                    int goodEntrance=!IsRectEmpty(&dockReveal);
                    int goodGrip=!IsRectEmpty(&dockGrip);
                    if(goodEntrance){
                        entrances++;
                        POINT at={(dockReveal.left+dockReveal.right)/2,(dockReveal.top+dockReveal.bottom)/2};
                        int old=action(at.x,at.y,sw);msg(WM_LBUTTONDOWN,at);
                        toolStripGeometry(sw);
                        ck("Intentional Controls entry shows existing gear/toolbar, no state change",
                           old==QUICK_CONTROLS&&keyboardTools&&action((toolLeft(0,sw)+toolRight(0,sw))/2,px(21),sw)==QUICK_SETTINGS&&
                           dtv_equal(&original,&dockTree)&&!dirty);
                    }
                    if(goodGrip){
                        grips++;POINT g={(dockGrip.left+dockGrip.right)/2,(dockGrip.top+dockGrip.bottom)/2},screen=g;
                        ClientToScreen(window,&screen);
                        proc(window,WM_KEYDOWN,VK_ESCAPE,0);
                        ck("Compact grip is actual caption, not an overlapping divider",
                           proc(window,WM_NCHITTEST,0,MAKELPARAM(screen.x,screen.y))==HTCAPTION&&dividerAt(g)<0);
                    }
                    proc(window,WM_KEYDOWN,VK_ESCAPE,0);
                    // Try a genuine compact edit on the first reachable example.
                    if(!compactEdits){
                        int id;POINT from,to;
                        if(findZone(DT_ZONE_CENTER,&id,&from,&to)){
                            msg(WM_LBUTTONDOWN,from);msg(WM_MOUSEMOVE,to);
                            ck("Compact body drag obtains the same canonical swap preview",dragPlanValid&&dtv_equal(&original,&dockTree));
                            DTVState next=dragPlan.next;
                            proc(window,WM_KEYDOWN,VK_ESCAPE,0);msg(WM_LBUTTONUP,to);
                            ck("Compact cancel restores original tree",dtv_equal(&original,&dockTree)&&!dirty);
                            msg(WM_LBUTTONDOWN,from);msg(WM_MOUSEMOVE,to);msg(WM_LBUTTONUP,to);
                            arrange(sw,sh);
                            ck("Compact committed swap exact and all routes recover",dtv_equal(&next,&dockTree)&&actualRoutes());
                            dockTree=original;publishDockOrder();dockGeomValid=0;dockMotionID=-1;dirty=0;arrange(sw,sh);
                            compactEdits++;
                        }
                    }
                    proc(window,WM_KEYDOWN,VK_TAB,0);
                    ck("Tab offers full controls even when compact",keyboardTools&&
                       dtv_equal(&original,&dockTree)&&!dirty);
                    proc(window,WM_ACTIVATE,WA_INACTIVE,0);
                    ck("Focus loss restores graph-only targets",!keyboardTools&&actualRoutes());
                    proc(window,WM_KEYDOWN,VK_TAB,0);
                    proc(window,WM_MOUSELEAVE,0,0);
                    ck("Pointer exit restores graph-only targets",!keyboardTools&&actualRoutes());
                }
                ck("Pure resize and chrome never serialize projection",dtv_equal(&original,&dockTree)&&!dirty);
            }
            SetWindowPos(window,NULL,0,0,w,h,SWP_NOZORDER|SWP_NOMOVE|SWP_NOACTIVATE);
            arrange(w,h);
            ck("Re-expand restores original geometry with no layout changes",
               !memcmp(large.pane,dockGeom.pane,sizeof large.pane)&&dtv_equal(&original,&dockTree)&&!dirty&&actualRoutes());
        }
    }
    printf("Custom stress %d states: compact chrome %d, safe entrances %d, safe grips %d\n",total,collapsed,entrances,grips);
    ck("Compact cases retain actual pointer entry and movement grip",collapsed>0&&entrances==collapsed&&grips==collapsed&&compactEdits>0);
}
int main(void){
    QueryPerformanceFrequency(&frequency);
    gestures();dividerGesture();matrix();cappedReadout();customStress();
    if(window)DestroyWindow(window);window=NULL;
    printf("%d native dock checks, %d failures\n",checks,bad);return bad!=0;
}
