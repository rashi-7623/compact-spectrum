/* Archived Window-only preview fixture, deliberately without COMPACT_UI_TEST.
 * Hidden owned STATIC windows only; no real app startup, audio, shell
 * discovery, input injection or work profile. Direct callback calls only. */
#define COMPACT_DISABLED_TEST
#include "../windows.c"
void meter_analyze(const double *a,size_t an,const double*b,size_t bn,double*c,size_t cn,
                   double*d,size_t dn,double*e,size_t en){
    (void)a;(void)an;(void)b;(void)bn;(void)c;(void)cn;(void)d;(void)dn;(void)e;(void)en;
    abort(); // any unexpected actual analysis invalidates this fixture
}
#ifdef COMPACT_DESKTOP_MOCK_TEST
#error Must test the archived preview gate
#endif
static int checks,bad;
static void ck(const char*s,int ok){printf("%s %s\n",ok?"PASS":"FAIL",s);checks++;bad+=!ok;}
static RECT orig;
static LONG_PTR oldStyle,oldEx;
static int unchanged(void){
    RECT r={0};
    return !locked&&!deskPending&&!deskMainHidden&&!hotkeyRegistered&&
        !IsWindowVisible(window)&&GetParent(window)==NULL&&GetWindowRect(window,&r)&&
        EqualRect(&r,&orig)&&GetWindowLongPtrW(window,GWL_STYLE)==oldStyle&&
        GetWindowLongPtrW(window,GWL_EXSTYLE)==oldEx;
}
int main(int argc,char**argv){
    if(argc>1&&!strcmp(argv[1],"--compact-desktop-renderer")){
        int rejected=deRendererMode();
        puts(rejected?"PASS production internal renderer rejected before ordinary initialization":
                      "FAIL internal renderer accepted");
        return !rejected;
    }
    ck("Normal command is not internal renderer",!deRendererMode());
    opt=defaults;style=automatic;display=FIXED_DISPLAY;work=(Workspace)INITIAL_WORKSPACE;
    window=CreateWindowW(L"STATIC",L"Owned hidden gate",WS_POPUP,0,0,600,300,NULL,NULL,NULL,NULL);
    panel=CreateWindowW(L"STATIC",L"Owned hidden panel",WS_POPUP,0,0,600,570,NULL,NULL,NULL,NULL);
    if(!window||!panel||IsWindowVisible(window)||IsWindowVisible(panel))return 2;
    GetWindowRect(window,&orig);oldStyle=GetWindowLongPtrW(window,GWL_STYLE);oldEx=GetWindowLongPtrW(window,GWL_EXSTYLE);
    Workspace expected=work;
    ck("Direct public route unavailable", (setLock(1),unchanged()&&desktopNoticeUntil&&desktopHint==desktopUnavailable));
    ck("Toolbar route unavailable",(toggle(QUICK_DESKTOP),unchanged()&&desktopNoticeUntil));
    ck("D key route unavailable",(proc(window,WM_KEYDOWN,'D',0),unchanged()&&desktopNoticeUntil));
    ck("Window request clears notice",(setLock(0),unchanged()&&!desktopNoticeUntil));
    ck("Process-local small-trial flag cannot enable renderer",
       SetEnvironmentVariableW(L"COMPACT_DESKTOP_TEST_SMALL",L"1")&&(setLock(1),unchanged()&&desktopHint==desktopUnavailable));
    SetEnvironmentVariableW(L"COMPACT_DESKTOP_TEST_SMALL",NULL);
    tab=PLACEMENT;scrollY=0;focused=0;hoveredRow=-1;measureSheet();
    ck("Placement has preserved Window control",rowAt(0).kind==PLACE&&rowEnabled(rowAt(0)));
    panelClick(410,rowY(0)+12);
    ck("Placement pointer cannot enable Desktop",unchanged()&&desktopHint==desktopUnavailable);
    focused=0;panelKey(VK_RIGHT);
    ck("Placement keyboard cannot enable Desktop",unchanged()&&desktopHint==desktopUnavailable);
    ck("Placement help discloses unavailable reason",strstr(panelHint(),"safety")!=NULL);
    // Saved Desktop bit is a request only. No process or shell call.
    restoreLock=1;dirty=0;desktopRestoreSavedRequest();
    ck("Legacy Desktop request resolves to Window",unchanged()&&!restoreLock&&dirty&&desktopHint==desktopUnavailable);
    ck("Disabling does not modify existing meter workspace",!memcmp(&expected,&work,sizeof expected));
    ck("Invalidation, opacity and shutdown have no renderer side effects",
       (desktopInvalidate(),desktopSetOpacity(10),desktopStop(NULL,0),desktopShutdown(),unchanged()&&!desktopDeferExit()));
    desktopNoticeUntil=GetTickCount64();repaint=0;updateDesktop();
    ck("Temporary status expires and redraws",!desktopNoticeUntil&&repaint);
    DestroyWindow(panel);DestroyWindow(window);
    printf("%d production gate checks, %d failures\n",checks,bad);
    return bad!=0;
}
