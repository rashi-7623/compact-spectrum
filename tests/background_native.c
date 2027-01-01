/* Opt-in noninteractive native media/plot fixture. Run from an isolated
 * directory with original generated fixtures/ only; no window shown/audio. */
#define COMPACT_UI_TEST
#include "../windows.c"
static int checks,failures;
static void ck(const char *s,int ok){printf("%s %s\n",ok?"PASS":"FAIL",s);checks++;failures+=!ok;}
typedef struct {HDC dc;HBITMAP dib;uint32_t *p;int w,h;} TestCanvas;
static TestCanvas canvasNew(int w,int h){
    TestCanvas c={.w=w,.h=h};BITMAPINFO b={0};b.bmiHeader=(BITMAPINFOHEADER){sizeof(BITMAPINFOHEADER),w,-h,1,32,BI_RGB};
    c.dc=CreateCompatibleDC(NULL);c.dib=CreateDIBSection(c.dc,&b,DIB_RGB_COLORS,(void**)&c.p,NULL,0);
    if(c.dib)SelectObject(c.dc,c.dib);return c;
}
static void clear(TestCanvas *c,uint32_t rgb){GdiFlush();for(int i=0;i<c->w*c->h;i++)c->p[i]=rgb;}
static void freeCanvas(TestCanvas *c){if(c->dc)DeleteDC(c->dc);if(c->dib)DeleteObject(c->dib);}
static int closeRgb(E2Rgb a,E2Rgb b,int tol){return abs(a.r-b.r)<=tol&&abs(a.g-b.g)<=tol&&abs(a.b-b.b)<=tol;}
static E2Rgb bgRgb(void){return opt.light?(E2Rgb){249,249,249}:(E2Rgb){10,10,10};}
static int openFile(const WCHAR *relative,int wic){
    WCHAR path[MAX_PATH];if(!GetFullPathNameW(relative,MAX_PATH,path,NULL))return 0;
    if(!wic)return loadMedia(path);
    Media m={0};Startup startup={1};
    if(!gdip&&GdiplusStartup(&gdip,&startup,NULL))return 0;
    if(!loadPicture(&m,path)||!pictureReadable(&m)){disposeMedia(&m);return 0;}
    disposeMedia(&media);media=m;mediaIdentity++;mediaFrameVersion++;return 1;
}
static const E2Straight source[4]={{231,61,199,0},{220,100,40,128},{1,2,3,255},{240,250,255,255}};
static void alphaGrid(const char *label,const E2Straight *rgba,TestCanvas *c){
    int baseChecks=checks;
    for(int lock=0;lock<=1;lock++)for(int light=0;light<=1;light++)for(int d=0;d<=100;d+=50)for(int o=0;o<=100;o+=50){
        locked=lock;opt.light=light;opt.clear=0;setBackgroundValues((E2Background){d,o},0);
        uint32_t base=lock?0x010203:monoPixel(bgRgb());clear(c,base);
        int painted=paintMedia(c->dc,0,0,c->w,c->h);GdiFlush();
        int ok=painted==(o!=0);
        for(int y=0;y<c->h;y++)for(int x=0;x<c->w;x++){
            E2Premul src=e2_premultiply(rgba[x]);E2Premul expected,final;
            e2_media_premul(src,(E2Background){d,o},&expected);
            e2_over(expected,e2_opaque(bgRgb()),&final);
            if(lock&&o&&final.r==1&&final.g==2&&final.b==3)final.b=4;
            E2Rgb want=o?(E2Rgb){final.r,final.g,final.b}:pixelRgb(base);
            E2Rgb actual=pixelRgb(c->p[y*c->w+x]);
            if(!closeRgb(want,actual,2)){
                if(ok)printf("    %s lock=%d light=%d D/O=%d/%d at %d,%d expected=%d,%d,%d actual=%d,%d,%d\n",label,lock,light,d,o,x,y,want.r,want.g,want.b,actual.r,actual.g,actual.b);
                ok=0;
            }
            if(o){E2Premul got=media.cachePixels[y*c->w+x];E2Premul ew=lock?final:expected;
                ok&=e2_premul_valid(got)&&got.a==ew.a&&closeRgb((E2Rgb){got.r,got.g,got.b},(E2Rgb){ew.r,ew.g,ew.b},1);}
        }
        char text[160];snprintf(text,sizeof text,"%s actual PBGRA/cache/display lock=%d theme=%d D/O=%d/%d",label,lock,light,d,o);ck(text,ok);
    }
    printf("%s grid %d checks\n",label,checks-baseChecks);
}
static void mediaTests(void){
    TestCanvas c=canvasNew(4,4);if(!c.p){ck("4x4 native DIB",0);return;}
    for(int wic=0;wic<=1;wic++){
        ck(wic?"WIC real PNG decode":"GDI+ real PNG decode",openFile(L"fixtures\\alpha.png",wic));
        if(media.image||media.pixels)alphaGrid(wic?"WIC PNG":"GDI+ PNG",source,&c);
        setBackgroundValues((E2Background){0,100},0);opt.light=0;opt.clear=0;
        locked=0;clear(&c,0x0a0a0a);paintMedia(c.dc,0,0,4,4);GdiFlush();
        ck("Non-keyed Window preserves real RGB(1,2,3) opaque pixel",(c.p[2]&0xffffff)==0x010203);
        locked=1;clear(&c,0x010203);paintMedia(c.dc,0,0,4,4);GdiFlush();
        ck("Keyed Desktop real RGB(1,2,3) nudged exactly once to RGB(1,2,4)",(c.p[2]&0xffffff)==0x010204);
        setBackgroundValues((E2Background){0,0},0);clear(&c,0x010203);
        ck("Desktop zero media opacity leaves exact key and does not touch global alpha",!paintMedia(c.dc,0,0,4,4)&&(c.p[2]&0xffffff)==0x010203);
    }
    locked=0;setBackgroundValues((E2Background){0,100},0);
    ck("Real GIF decode with two frames",openFile(L"fixtures\\alpha.gif",0)&&media.count==2);
    if(media.image&&media.count==2){
        E2Straight gif[4]={{255,0,255,0},{220,100,40,255},{1,2,3,255},{240,250,255,255}};
        alphaGrid("GIF frame0",gif,&c);
        E2Straight reversed[4]={gif[3],gif[2],gif[1],gif[0]};locked=0;paused=0;media.next=0;
        uint64_t frame=mediaFrameVersion;advanceMedia();
        ck("GIF real frame advance invalidates cache",media.index==1&&mediaFrameVersion==frame+1);
        alphaGrid("GIF frame1",reversed,&c);
    }
    uint64_t identity=mediaIdentity;void *image=media.image;WCHAR old[2048];memcpy(old,background,sizeof old);
    ck("Missing/invalid path retains media/identity and settings",!openFile(L"fixtures\\not-present.png",0)&&
       !openFile(L"fixtures\\broken.png",0)&&identity==mediaIdentity&&image==media.image&&!memcmp(old,background,sizeof old));
    freeCanvas(&c);
    locked=0;opt.light=0;opt.clear=0;setBackgroundValues((E2Background){0,100},0);paused=0;
    ck("Actual MF silent H264 decode",openFile(L"fixtures\\changes.mp4",0)&&media.reader&&media.worker);
    c=canvasNew(640,360);
    if(media.reader&&c.p){
        clear(&c,0x0a0a0a);ck("MF first frame painted",paintMedia(c.dc,0,0,640,360));GdiFlush();
        E2Rgb first=pixelRgb(c.p[180*640+320]);int opaque=1;
        for(int i=0;i<c.w*c.h;i++)opaque&=media.cachePixels[i].a==255;
        ck("MF opaque exact alpha despite RGB32 padding",opaque&&first.r>235&&first.g>235&&first.b>235);
        uint64_t frame=mediaFrameVersion;E2Rgb now=first;ULONGLONG deadline=GetTickCount64()+2500;
        while(GetTickCount64()<deadline&&now.r>32){
            advanceMedia();clear(&c,0x0a0a0a);paintMedia(c.dc,0,0,640,360);GdiFlush();now=pixelRgb(c.p[180*640+320]);Sleep(15);
        }
        ck("Actual MF worker frame changes white to black",mediaFrameVersion>frame&&now.r<32&&now.g<32&&now.b<32);
        printf("MF source %ux%u aperture %ld,%ld -> %ld,%ld first RGB=%d/%d/%d final=%d/%d/%d\n",media.w,media.h,media.aperture.left,media.aperture.top,media.aperture.right,media.aperture.bottom,first.r,first.g,first.b,now.r,now.g,now.b);
        setBackgroundValues((E2Background){50,50},0);clear(&c,0x0a0a0a);paintMedia(c.dc,0,0,640,360);GdiFlush();
        ck("MF changed opacity actual dark frame alpha=128",media.cachePixels[0].a==128&&closeRgb(pixelRgb(c.p[180*640+320]),(E2Rgb){5,5,5},2));
    }
    freeCanvas(&c);ck("Remove media and no-paint",loadMedia(L"")&&!mediaShown());
}
static void plotTests(void){
    TestCanvas c=canvasNew(101,61);if(!c.p){ck("plot DIB",0);return;}
    opt=defaults;style=automatic;display=FIXED_DISPLAY;dynamics=DEFAULT_DYNAMICS;work=INITIAL_WORKSPACE;
    ck("New native Stereo/Scope defaults Mono",work.paint[STEREO].palette==MONO&&work.paint[SCOPE].palette==MONO);
    legacyWorkspace();ck("Legacy missing workspace retains inherited palettes",work.paint[STEREO].palette==SHARED&&work.paint[SCOPE].palette==SHARED);
    work=INITIAL_WORKSPACE;plot=(Plot){.data=c.p,.stride=c.w,.right=c.w,.bottom=c.h};
    locked=0;opt.clear=0;opt.light=0;plotColorKey=0;monoFrameActive=1;
    for(int y=0;y<c.h;y++)for(int x=0;x<c.w;x++)c.p[y*c.w+x]=x<50?0xf8f8f8:0x080808;
    uint32_t before[101*61];memcpy(before,c.p,sizeof before);
    monoPrepare(SCOPE,0,0,c.w,c.h,E2_SAMPLE_KNOWN,1,1,0,100,100);
    MonoTiles *tiles=&monoTiles[SCOPE];
    ck("Known bright/dark tiles polarity",monoChoiceAt(tiles,10,25)->black&&!monoChoiceAt(tiles,90,25)->black);
    Vertex v[2]={{5,25},{95,25}};if(tiles->anyHalo)monoStrokePass(tiles,v,2,1);monoStrokePass(tiles,v,2,0);
    int ok=1;double minContrast=21;
    for(int x=6;x<95;x++)if(x<40||x>61){double ratio=e2_ratio(&monoLuma,pixelRgb(before[25*101+x]),pixelRgb(c.p[25*101+x]));minContrast=fmin(minContrast,ratio);ok&=ratio>=3;}
    ck("Actual crisp Mono line crosses bright/dark >3:1 away from mixed tile",ok);
    printf("Uniform region minimum actual contrast %.3f:1\n",minContrast);
    // Uniform actual colour swaps update on new frame, unchanged epoch.
    uint64_t epoch=tiles->epoch;clear(&c,0xf8f8f8);
    monoPrepare(SCOPE,0,0,c.w,c.h,E2_SAMPLE_KNOWN,1,2,0,100,100);
    ck("Bright video frame chooses black immediately with same epoch",tiles->epoch==epoch&&monoChoiceAt(tiles,90,25)->black);
    clear(&c,0x080808);monoPrepare(SCOPE,0,0,c.w,c.h,E2_SAMPLE_KNOWN,1,3,0,100,100);
    ck("Dark next frame chooses white immediately with same epoch",tiles->epoch==epoch&&!monoChoiceAt(tiles,90,25)->black);
    monoPrepare(SCOPE,0,0,c.w,c.h,E2_UNKNOWN,1,4,0,100,40);
    ck("Unknown backdrop dual outline not numeric claim",tiles->anyHalo&&!monoChoiceAt(tiles,90,25)->known);
    clear(&c,0x010203);plotColorKey=1;monoStrokePass(tiles,v,2,1);monoStrokePass(tiles,v,2,0);
    ck("Unknown key foreground core and halo survive",c.p[25*101+50]!=0x010203&&c.p[24*101+50]!=0x010203&&c.p[23*101+50]==0x010203);
    monoPrepare(SCOPE,0,0,c.w,c.h,E2_THEME_ONLY,1,5,50,100,100);
    ck("No media theme retains old direct renderer",!tiles->enabled);
    work.paint[SCOPE]=(Paint){EMBER};monoPrepare(SCOPE,0,0,c.w,c.h,E2_SAMPLE_KNOWN,2,5,0,100,100);
    ck("Explicit non-Mono not recolored",!tiles->enabled);
    plotColorKey=0;monoFrameActive=0;clear(&c,0x725e40);
    activePaint=LEVELS;opt.labels=0;style.rmsStyle=1;resetGraph=1;frameTime=1;
    double zero[2]={0,0};drawLevels(0,0,c.w,c.h,0xabcdef,zero,zero);
    ok=1;for(int i=0;i<c.w*c.h;i++)ok&=c.p[i]==0x725e40;ck("Actual silent RMS leaves every background pixel",ok);
    double p[2]={.1,.2},r[2]={.05,.1};resetGraph=1;drawLevels(0,0,c.w,c.h,0xabcdef,p,r);
    int fill=0,top=0;for(int y=0;y<c.h;y++)for(int x=0;x<c.w;x++){int diff=c.p[y*c.w+x]!=0x725e40;fill+=diff;if(y<10)top+=diff;}
    ck("Actual partial RMS preserves empty top and draws calibrated signal",fill>0&&top==0);
    clear(&c,0xf8f8f8);monoFrameActive=0;resetGraph=1;
    drawLevels(0,0,c.w,c.h,0xabcdef,p,r);memcpy(before,c.p,sizeof before);
    clear(&c,0xf8f8f8);monoFrameActive=1;resetGraph=1;
    monoPrepare(LEVELS,0,0,c.w,c.h,E2_SAMPLE_KNOWN,3,5,0,100,100);
    drawLevels(0,0,c.w,c.h,0xabcdef,p,r);
    int blackMarkers=0,sameFill=1;
    for(int i=0;i<c.w*c.h;i++){
        if(c.p[i]==0&&before[i]==pixelValue(WHITE))blackMarkers++;
        else if(before[i]!=pixelValue(WHITE))sameFill&=before[i]==c.p[i];
    }
    ck("Adaptive RMS peak is black on bright; fill, position, geometry unchanged",blackMarkers>0&&sameFill);
    static double waves[8192*2];trace=waves;traceFrames=8192;traceEnd=8192;rate=displayRate=48000;
    for(int i=0;i<traceFrames;i++){waves[2*i]=.55*sin(i*.037);waves[2*i+1]=.50*cos(i*.061);}
    opt.grid=0;opt.labels=0;style.stereoPoint=2;work.paint[STEREO]=(Paint){MONO};
    activePaint=STEREO;clear(&c,0xf8f8f8);monoPrepare(STEREO,0,0,c.w,c.h,E2_SAMPLE_KNOWN,4,1,0,100,100);
    drawStereo(0,0,c.w,c.h,0,p,0);
    int dark=0;for(int i=0;i<c.w*c.h;i++)dark+=((c.p[i]&0xff)<64);
    clear(&c,0x080808);monoPrepare(STEREO,0,0,c.w,c.h,E2_SAMPLE_KNOWN,4,2,0,100,100);
    drawStereo(0,0,c.w,c.h,0,p,0);
    int bright=0;for(int i=0;i<c.w*c.h;i++)bright+=((c.p[i]&0xff)>200);
    ck("Actual Stereo points adapt on bright and dark with age retained",dark>0&&bright>0);
    memset(waves,0,sizeof waves);clear(&c,0x080808);drawStereo(0,0,c.w,c.h,0,p,0);
    ok=1;for(int i=0;i<c.w*c.h;i++)ok&=c.p[i]==0x080808;ck("Silent adaptive Stereo emits no dots or outline",ok);
    monoFrameActive=0;plot=(Plot){0};freeCanvas(&c);
}
int main(void){
    QueryPerformanceFrequency(&frequency);opt=defaults;style=automatic;
    if(!GetFileAttributesW(L"fixtures\\alpha.png")||GetFileAttributesW(L"fixtures\\alpha.png")==INVALID_FILE_ATTRIBUTES)return 3;
    if(FAILED(CoInitializeEx(NULL,COINIT_MULTITHREADED)))return 4;
    mediaTests();plotTests();disposeMedia(&media);if(mfReady)MFShutdown();if(gdip)GdiplusShutdown(gdip);CoUninitialize();
    printf("%d native background checks, %d failures\n",checks,failures);return failures!=0;
}
