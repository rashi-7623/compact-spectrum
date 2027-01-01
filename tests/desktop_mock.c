/* G2: owned, hidden mock parent only. Never discovers or modifies Explorer.
 * Same executable is the restricted job-owned renderer subprocess.
 * Run from an isolated directory. No actual tray/hotkey/input or shell UI. */
#define COMPACT_UI_TEST
#define COMPACT_DESKTOP_MOCK_TEST
#include "../windows.c"
static int checks,bad;
static void ck(const char *s,int ok){printf("%s %s\n",ok?"PASS":"FAIL",s);fflush(stdout);checks++;bad+=!ok;}
static HWND root,icons,listView,worker,mainControl;
static ATOM mockClass(const WCHAR *name){WNDCLASSW wc={.lpfnWndProc=DefWindowProcW,.hInstance=GetModuleHandleW(NULL),.lpszClassName=name};return RegisterClassW(&wc);}
static int mockTree(void){
    HINSTANCE inst=GetModuleHandleW(NULL);
    root=CreateWindowExW(WS_EX_TOOLWINDOW|WS_EX_NOACTIVATE|WS_EX_NOREDIRECTIONBITMAP,L"CompactE1MockRoot",L"",
                         WS_POPUP,0,0,640,400,NULL,NULL,inst,NULL);
    if(!root)return 0;
    worker=CreateWindowExW(0,L"CompactE1MockWorker",L"",WS_CHILD|WS_VISIBLE,0,0,640,400,root,NULL,inst,NULL);
    icons=CreateWindowExW(WS_EX_LAYERED,L"CompactE1MockIcons",L"",WS_CHILD|WS_VISIBLE,0,0,640,400,root,NULL,inst,NULL);
    listView=CreateWindowExW(0,L"CompactE1MockList",L"",WS_CHILD|WS_VISIBLE,0,0,640,400,icons,NULL,inst,NULL);
    if(!worker||!icons||!listView)return 0;
    SetLayeredWindowAttributes(icons,0,255,LWA_ALPHA);
    SetWindowPos(icons,HWND_TOP,0,0,0,0,SWP_NOMOVE|SWP_NOSIZE|SWP_NOACTIVATE);
    return !IsWindowVisible(root)&&!IsWindowVisible(icons)&&!IsWindowVisible(listView)&&!IsWindowVisible(worker);
}
static void pumpMock(void){
    MSG m;for(int i=0;i<32&&PeekMessageW(&m,NULL,0,0,PM_REMOVE);i++){TranslateMessage(&m);DispatchMessageW(&m);}
}
static int waitActive(DesktopLink *l,double maxms){
    ULONGLONG deadline=GetTickCount64()+(ULONGLONG)maxms;
    while(GetTickCount64()<deadline){
        pumpMock();LONG state=deRead(&l->s->status);
        if(state==DE_ACTIVE)return 1;
        if(state==DE_FAILED||state==DE_DONE||WaitForSingleObject(l->process,0)!=WAIT_TIMEOUT)return 0;
        Sleep(5);
    }return 0;
}
static void report(DesktopLink *l){
    printf("  status=%ld reason=%ld process=%lu child=%llu heartbeat=%llu frames=%ld\n",
       (long)deRead(&l->s->status),(long)deRead(&l->s->reason),GetProcessId(l->process),
       (unsigned long long)InterlockedCompareExchange64(&l->s->childWindow,0,0),
       (unsigned long long)deHeartbeat(l->s),(long)deRead(&l->s->frames));
}
static int awaitExit(DesktopLink *l,int request){
    if(request)deStop(l);
    ULONGLONG deadline=GetTickCount64()+3500;
    for(;;){
        pumpMock();
        if(dePollExit(l))return 1;
        if(GetTickCount64()>=deadline)return 0;
        Sleep(5);
    }
}
static int launch(DesktopLink *l,E1Rect target,uint64_t ticket){
    return deStart(l,mainControl,target,153,ticket,root);
}
static HWND ownedChild(DesktopLink *l){return deHwnd((E1Id)InterlockedCompareExchange64(&l->s->childWindow,0,0));}
static int validChild(DesktopLink *l,E1Rect want){
    HWND h=ownedChild(l);DWORD pid=0;RECT bounds;BYTE alpha=0;COLORREF key=0;DWORD flags=0;
    return h&&GetWindowThreadProcessId(h,&pid)&&pid==GetProcessId(l->process)&&GetParent(h)==root&&
       GetTopWindow(root)==icons&&GetWindow(icons,GW_HWNDNEXT)==h&&GetWindow(h,GW_HWNDNEXT)==worker&&
       !GetWindow(worker,GW_HWNDNEXT)&&GetWindowRect(h,&bounds)&&e1_eq_rect(deRect(bounds),want)&&
       GetLayeredWindowAttributes(h,&key,&alpha,&flags)&&alpha==153&&key==RGB(1,2,3)&&flags==(LWA_COLORKEY|LWA_ALPHA)&&
       !IsWindowVisible(h)&&!IsWindowVisible(mainControl);
}
static int waitFrames(DesktopLink *l,uint64_t seq){
    ULONGLONG deadline=GetTickCount64()+800;while(GetTickCount64()<deadline){pumpMock();
        if((uint64_t)InterlockedCompareExchange64(&l->s->presented,0,0)>=seq)return 1;Sleep(2);}return 0;
}
static void frameProof(DesktopLink *l,E1Rect want){
    int w=want.r-want.l,h=want.b-want.t;
    uint32_t *p=malloc((size_t)w*h*4);
    for(int y=0;y<h;y++)for(int x=0;x<w;x++)p[y*w+x]=y<h/2?0x00555500:0x00005588;
    ck("IPC mailbox transmits real raster and renderer GDI draws",dePublish(l,p,w,h)&&waitFrames(l,l->seq)&&
       deRead(&l->s->mockFirstPixel)==0x555500&&deRead(&l->s->mockLastPixel)==0x005588);
    for(int y=0;y<h;y++)for(int x=0;x<w;x++)p[y*w+x]=x<w/2?0x00dd0033:0x0000ee55;
    ck("Successive changed raster renders, not first-frame-only",dePublish(l,p,w,h)&&waitFrames(l,l->seq)&&
       deRead(&l->s->mockFirstPixel)==0xdd0033&&deRead(&l->s->mockLastPixel)==0x00ee55);
    LONG beforeMiss=deRead(&l->s->missed);
    InterlockedExchange(&l->s->slot[0].state,DE_READING);InterlockedExchange(&l->s->slot[1].state,DE_READING);
    ULONGLONG started=GetTickCount64();
    ck("Busy render slots drop immediately instead of waiting on child",!dePublish(l,p,w,h)&&deRead(&l->s->missed)==beforeMiss+1&&GetTickCount64()-started<50);
    InterlockedExchange(&l->s->slot[0].state,DE_FREE);InterlockedExchange(&l->s->slot[1].state,DE_FREE);
    ck("Wrong dimensions cannot enter mailbox",!dePublish(l,p,w-1,h));
    InterlockedExchange(&l->s->opacity,101);SetEvent(l->frame);Sleep(80);pumpMock();
    BYTE alpha=0;COLORREF key;DWORD flags;
    ck("Global layer opacity changes independently via real SLA",GetLayeredWindowAttributes(ownedChild(l),&key,&alpha,&flags)&&alpha==101&&key==RGB(1,2,3));
    HRGN region=CreateRectRgn(0,0,0,0);int noCut=GetWindowRgn(ownedChild(l),region)==ERROR;
    DeleteObject(region);ck("Owned render rectangle has no icon-shaped region cuts",noCut);
    free(p);
}
static double synthTrace[16384],synthDb[4096];
static void nativeFrame(DesktopLink *l,E1Rect target){
    window=mainControl;modalFrame=1;expanded=0;opt=defaults;style=automatic;display=FIXED_DISPLAY;
    work=INITIAL_WORKSPACE;options=standard;dropLegacyDock();dpi=1;fonts();mode=SCOPE;
    work.paint[SCOPE]=(Paint){MONO};trace=synthTrace;traceFrames=8192;traceEnd=8192;
    rate=displayRate=48000;paused=1;
    historyReset(&audioHistory,48000);
    for(int i=0;i<8192;i++){double v[2]={.4*sin(.04*i),.35*sin(.07*i)};
        synthTrace[2*i]=v[0];synthTrace[2*i+1]=v[1];historySample(&audioHistory,v);}
    for(int i=0;i<4096;i++)synthDb[i]=-60;
    monitorRect=(RECT){target.l,target.t,target.r,target.b};
    desktopLink=*l;locked=1;repaint=resetGraph=1;
    meter_draw(synthDb,4096,1);GdiFlush();*l=desktopLink;
    desktopLink=(DesktopLink){0};locked=0;
    ck("Actual production meter_draw projects to renderer dimensions and mailbox",plot.data&&
       plot.stride==target.r-target.l&&waitFrames(l,l->seq)&&l->seq>=3);
    int w=target.r-target.l,h=target.b-target.t;FILE *f=fopen("g2-renderer-graph.bmp","wb");
    if(f&&plot.data){
        BITMAPFILEHEADER fh={0x4d42,sizeof(BITMAPFILEHEADER)+sizeof(BITMAPINFOHEADER)+w*h*4,0,0,sizeof(BITMAPFILEHEADER)+sizeof(BITMAPINFOHEADER)};
        BITMAPINFOHEADER bh={sizeof bh,w,-h,1,32,BI_RGB,w*h*4,0,0,0,0};
        fwrite(&fh,sizeof fh,1,f);fwrite(&bh,sizeof bh,1,f);fwrite(plot.data,4,(size_t)w*h,f);fclose(f);
    }else if(f)fclose(f);
    // Compose an original synthetic icon in an owned offscreen DIB. Real OS
    // Z-order of the hidden mock was checked separately, not a desktop screen.
    if(plot.data){
        HDC dc=CreateCompatibleDC(NULL);BITMAPINFO bi={0};bi.bmiHeader=(BITMAPINFOHEADER){sizeof(BITMAPINFOHEADER),w,-h,1,32,BI_RGB};
        uint32_t *bits=NULL;HBITMAP bmp=CreateDIBSection(dc,&bi,DIB_RGB_COLORS,(void**)&bits,NULL,0);
        if(bmp&&bits){
            SelectObject(dc,bmp);memcpy(bits,plot.data,(size_t)w*h*4);
            for(int i=0;i<w*h;i++)if((bits[i]&0xffffff)==0x010203)bits[i]=0x243446;
            SetDCBrushColor(dc,RGB(240,181,80));RECT icon={w/2-15,h/2-15,w/2+15,h/2+15};
            FillRect(dc,&icon,GetStockObject(DC_BRUSH));SetTextColor(dc,RGB(255,255,255));SetBkMode(dc,TRANSPARENT);
            TextOutW(dc,w/2-22,h/2+18,L"Test icon",9);GdiFlush();
            FILE *out=fopen("g2-mock-overlap.bmp","wb");if(out){
                BITMAPFILEHEADER fh={0x4d42,sizeof(BITMAPFILEHEADER)+sizeof(BITMAPINFOHEADER)+w*h*4,0,0,sizeof(BITMAPFILEHEADER)+sizeof(BITMAPINFOHEADER)};
                fwrite(&fh,sizeof fh,1,out);fwrite(&bi.bmiHeader,sizeof bi.bmiHeader,1,out);fwrite(bits,4,(size_t)w*h,out);fclose(out);
            }
            ck("Owned offscreen icon overlays uninterrupted source, no source cutout",bits[(h/2)*w+w/2]==0xf0b550);
        }else ck("Owned offscreen icon proof",0);
        if(dc)DeleteDC(dc);if(bmp)DeleteObject(bmp);
    }
    releaseCanvas();window=NULL;modalFrame=0;
}
static void stopCase(const char *name,DesktopLink *l,HWND child,int request,int requireForced){
    int done=awaitExit(l,request);
    printf("%s: ",name);report(l);
    ck("Owned process signalled and no former child HWND",done&&!IsWindow(child));
    ck("Mock shell sibling order and normal main unchanged",(!IsWindow(root)||
          (GetTopWindow(root)==icons&&GetWindow(icons,GW_HWNDNEXT)==worker&&!GetWindow(worker,GW_HWNDNEXT)))&&deMainUnmodified(l->s));
    if(requireForced)ck("Own renderer job only killed after bounded grace",l->terminating&&done);
    deCloseLink(l);
}
int main(void){
    SetProcessDpiAwarenessContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2);
    if(deRendererMode())return 0;
    SetEnvironmentVariableW(L"COMPACT_DESKTOP_TEST_SMALL",NULL);
    mockClass(L"CompactE1MockRoot");mockClass(L"CompactE1MockIcons");mockClass(L"CompactE1MockList");mockClass(L"CompactE1MockWorker");
    mainControl=CreateWindowExW(WS_EX_TOOLWINDOW,L"STATIC",L"Hidden control",WS_POPUP,10,10,240,160,NULL,NULL,NULL,NULL);
    ck("Own hidden top-level control and shell fixture",mainControl&&mockTree());
    if(bad)return 1;
    E1Rect target={30,40,390,240};DesktopLink l={0};
    ck("Restricted same-executable job/private handle transport starts, normal mode no absolute limit",launch(&l,target,1)&&!l.s->trialDeadline);
    int active=l.s&&waitActive(&l,2000);
    ck("G2 actual owned child order / Z / bounds / layer style",active&&validChild(&l,target));
    if(!active){if(l.s){report(&l);awaitExit(&l,1);deCloseLink(&l);}return 1;}
    frameProof(&l,target);nativeFrame(&l,target);
    HWND child=ownedChild(&l);
    stopCase("Explicit unlock",&l,child,1,0);
    // A new competitor is an owned mock window, never a real shell change.
    HWND competitor=CreateWindowExW(0,L"STATIC",L"",WS_CHILD,0,0,1,1,root,NULL,NULL,NULL);
    ck("Unexpected sibling rejects preflight",launch(&l,target,2)&&!waitActive(&l,1200));
    if(l.s){ck("Rejected request exits with no shown child",awaitExit(&l,1)&&!ownedChild(&l));deCloseLink(&l);}
    DestroyWindow(competitor);
    E1Rect badTarget={600,350,960,550};
    ck("Out-of-work target rejected",launch(&l,badTarget,3)&&!waitActive(&l,1200));
    if(l.s){ck("Invalid bounds have no child",awaitExit(&l,1)&&!ownedChild(&l));deCloseLink(&l);}
    ck("Second explicit request independently validates",launch(&l,target,4)&&waitActive(&l,2000));
    if(l.s&&deRead(&l.s->status)==DE_ACTIVE){
        child=ownedChild(&l);SetWindowPos(root,NULL,10,0,0,0,SWP_NOSIZE|SWP_NOACTIVATE|SWP_NOZORDER);
        stopCase("Host geometry changed",&l,child,0,0);
        SetWindowPos(root,NULL,0,0,0,0,SWP_NOSIZE|SWP_NOACTIVATE|SWP_NOZORDER);
    }else if(l.s){report(&l);awaitExit(&l,1);deCloseLink(&l);}
    ck("Explicit retry before injected worker stall",launch(&l,target,5)&&waitActive(&l,2000));
    if(l.s&&deRead(&l.s->status)==DE_ACTIVE){
        child=ownedChild(&l);InterlockedExchange(&l.s->mockStall,1);Sleep(80);
        stopCase("Worker intentionally stalled",&l,child,1,1);
    }else if(l.s){report(&l);awaitExit(&l,1);deCloseLink(&l);}
    ck("Early canceled ticket starts privately",launch(&l,target,6));
    if(l.s){deStop(&l);ck("Early cancel drains process with no remaining child",awaitExit(&l,1)&&!IsWindow(ownedChild(&l)));deCloseLink(&l);}
    ck("Fresh ticket after canceled request is independent",launch(&l,target,7)&&waitActive(&l,2000));
    if(l.s&&deRead(&l.s->status)==DE_ACTIVE){
        child=ownedChild(&l);HANDLE retained=NULL;
        DuplicateHandle(GetCurrentProcess(),l.process,GetCurrentProcess(),&retained,SYNCHRONIZE,FALSE,0);
        CloseHandle(l.job);l.job=NULL; // same kernel close-on-owner-loss path
        ck("Closing last owned job handle kills renderer without cooperative ACK",retained&&WaitForSingleObject(retained,1800)==WAIT_OBJECT_0&&!IsWindow(child));
        if(retained)CloseHandle(retained);deCloseLink(&l);
    }else if(l.s){report(&l);awaitExit(&l,1);deCloseLink(&l);}
    ck("Actual main watchdog fixture enters private job",launch(&l,target,8)&&waitActive(&l,2000));
    if(l.s&&deRead(&l.s->status)==DE_ACTIVE){
        child=ownedChild(&l);desktopLink=l;l=(DesktopLink){0};
        window=mainControl;trayRegistered=hotkeyRegistered=1;deskPending=0;locked=1;deskMainHidden=0;deskWasVisible=0;
        checkDesktop=0;InterlockedExchange(&desktopLink.s->mockStall,1);ULONGLONG begun=GetTickCount64();
        while(desktopLink.process&&GetTickCount64()-begun<3800){updateDesktop();pumpMock();Sleep(10);}
        ck("Actual UI watchdog timed out, owned job removed child and blocked reattach",!desktopLink.process&&!locked&&
           desktopLink.blocked&&!IsWindow(child)&&!IsWindowVisible(mainControl));
        printf("  watchdog recovery elapsed=%llu ms\n",(unsigned long long)(GetTickCount64()-begun));
        if(desktopLink.process){deStop(&desktopLink);awaitExit(&desktopLink,1);deCloseLink(&desktopLink);}
        desktopLink=(DesktopLink){0};window=NULL;trayRegistered=hotkeyRegistered=0;
    }else if(l.s){report(&l);awaitExit(&l,1);deCloseLink(&l);}
    ck("Explicit retry with parent-loss fixture",launch(&l,target,9)&&waitActive(&l,2000));
    if(l.s&&deRead(&l.s->status)==DE_ACTIVE){
        child=ownedChild(&l);DestroyWindow(root);root=NULL;
        stopCase("Owned mock parent destroyed",&l,child,0,0);
    }else if(l.s){report(&l);awaitExit(&l,1);deCloseLink(&l);}
    if(root)DestroyWindow(root);root=NULL;
    ck("Own hidden shell recreated for class/deadline tests",mockTree());
    ck("Wrong main class child process starts privately",deStart(&l,root,target,153,11,root));
    if(l.s){
        ck("Wrong main class fails before creating any renderer HWND",!waitActive(&l,1200)&&awaitExit(&l,1)&&!ownedChild(&l));
        deCloseLink(&l);
    }
    // Explicit process-local trial environment only. Neither parent nor
    // renderer changes any machine/user environment setting.
    SetEnvironmentVariableW(L"COMPACT_DESKTOP_TEST_SMALL",L"1");
    ck("Timed child-alone mock starts with shared 18s deadline",launch(&l,target,12)&&waitActive(&l,2000));
    if(l.s&&deRead(&l.s->status)==DE_ACTIVE){
        child=ownedChild(&l);ULONGLONG absolute=l.s->trialDeadline,begin=GetTickCount64();
        ck("Absolute trial deadline at most 18s and positive",absolute>begin&&absolute-begin<=DE_TRIAL_MS);
        while(GetTickCount64()<absolute+2000&&WaitForSingleObject(l.process,0)==WAIT_TIMEOUT){pumpMock();Sleep(10);}
        int natural=WaitForSingleObject(l.process,0)==WAIT_OBJECT_0;
        ck("Renderer independent expiry without parent stop/heartbeat polling",natural&&GetTickCount64()>=absolute&&
           GetTickCount64()-absolute<1800&&!IsWindow(child)&&deRead(&l.s->status)==DE_DONE&&!l.stopAt);
        printf("  child-only absolute expiry delta=%llu ms\n",(unsigned long long)(GetTickCount64()-absolute));
        if(!natural)awaitExit(&l,1);ck("Timed child-only cleanup confirmed, main unchanged",dePollExit(&l)&&deMainUnmodified(l.s));
        deCloseLink(&l);
    }else if(l.s){report(&l);awaitExit(&l,1);deCloseLink(&l);}
    ck("Timed parent-watchdog mock starts separately",launch(&l,target,13)&&waitActive(&l,2000));
    if(l.s&&deRead(&l.s->status)==DE_ACTIVE){
        child=ownedChild(&l);ULONGLONG absolute=l.s->trialDeadline,stopTick=0,heartbeatOnStop=0;
        desktopLink=l;l=(DesktopLink){0};window=mainControl;trayRegistered=hotkeyRegistered=1;
        deskPending=0;locked=1;deskMainHidden=1;deskWasVisible=0;deskRestoreExplicit=0;checkDesktop=0;
        int stalled=0;
        while(desktopLink.process&&GetTickCount64()<absolute+3500){
            ULONGLONG now=GetTickCount64();
            // A child that stalls 200ms before expiry cannot cooperatively
            // see the deadline. Main's independent timer must stop it first,
            // not wait for the normal 1000ms stale heartbeat watchdog.
            if(!stalled&&now+200>=absolute){InterlockedExchange(&desktopLink.s->mockStall,1);stalled=1;}
            updateDesktop();pumpMock();
            if(desktopLink.process&&desktopLink.stopAt&&!stopTick){stopTick=desktopLink.stopAt;heartbeatOnStop=deHeartbeat(desktopLink.s);}
            Sleep(10);
        }
        ck("Parent absolute deadline stops even with fresh child heartbeat",stalled&&stopTick>=absolute&&stopTick-absolute<200&&
           stopTick-heartbeatOnStop<1000);
        printf("  parent deadline stop delta=%llu ms heartbeat age=%llu ms\n",(unsigned long long)(stopTick-absolute),(unsigned long long)(stopTick-heartbeatOnStop));
        ck("Timed stop: process exit/child absent, logical normal restored, no activation",!desktopLink.process&&!locked&&!deskMainHidden&&
           !IsWindow(child)&&!IsWindowVisible(mainControl)&&GetForegroundWindow()!=mainControl&&desktopLink.blocked);
        if(desktopLink.process){deStop(&desktopLink);awaitExit(&desktopLink,1);deCloseLink(&desktopLink);}
        desktopLink=(DesktopLink){0};window=NULL;trayRegistered=hotkeyRegistered=0;deskPending=deskMainHidden=0;
    }else if(l.s){report(&l);awaitExit(&l,1);deCloseLink(&l);}
    SetEnvironmentVariableW(L"COMPACT_DESKTOP_TEST_SMALL",NULL);
    if(root)DestroyWindow(root);root=NULL;
    DPI_AWARENESS_CONTEXT original=SetThreadDpiAwarenessContext(DPI_AWARENESS_CONTEXT_UNAWARE);
    int made=mockTree();SetThreadDpiAwarenessContext(original);
    ck("Own mock different DPI mode created hidden",made);
    if(made){
        ck("Actual non-PMv2 host rejected",launch(&l,target,14)&&!waitActive(&l,1200));
        if(l.s){ck("DPI mismatch no remaining child",awaitExit(&l,1)&&!IsWindow(ownedChild(&l)));deCloseLink(&l);}
    }
    if(root)DestroyWindow(root);DestroyWindow(mainControl);
    printf("%d E1 mock Win32 checks, %d failures\n",checks,bad);return bad!=0;
}
