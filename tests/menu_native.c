// Hidden Windows popup routes, owner-draw surface, and picker gestures.
// Only TrackPopupMenu / capture / cursor / Shift state are emulated. The
// app's real HMENU, message procedures, GDI, commands and modal wrapper run.
#define _WIN32_WINNT 0x0A00
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
static HWND localCapture;
static HWND WINAPI testSetCapture(HWND h){HWND was=localCapture;localCapture=h;return was;}
static HWND WINAPI testGetCapture(void){return localCapture;}
static BOOL WINAPI testReleaseCapture(void){localCapture=NULL;return TRUE;}
static HCURSOR WINAPI testSetCursor(HCURSOR h){return h;}
static int shiftDown;
static SHORT WINAPI testKeyState(int key){return key==VK_SHIFT&&shiftDown?(SHORT)0x8000:0;}
static BOOL WINAPI testPopup(HMENU,UINT,int,int,int,HWND,const RECT *);
#define SetCapture testSetCapture
#define GetCapture testGetCapture
#define ReleaseCapture testReleaseCapture
#define SetCursor testSetCursor
#define GetKeyState testKeyState
#define TrackPopupMenu testPopup
#define COMPACT_UI_TEST
#include "../windows.c"
#undef SetCapture
#undef GetCapture
#undef ReleaseCapture
#undef SetCursor
#undef GetKeyState
#undef TrackPopupMenu
static int checks,bad,popupCount,nextCommand,popupType,popupModal,popupReleased,popupReenter;
static POINT popupAt;
static HWND popupOwner;
static UINT popupFlags;
static void ck(const char *s,int ok){printf("%s %s\n",ok?"PASS":"FAIL",s);checks++;bad+=!ok;}
static BOOL WINAPI testPopup(HMENU m,UINT flags,int x,int y,int unused,HWND owner,const RECT *r){
    (void)unused;(void)r;
    popupCount++;popupAt=(POINT){x,y};popupOwner=owner;popupFlags=flags;
    popupModal=modalDepth>0;popupReleased=localCapture==NULL;
    popupType=GetMenuItemID(m,0)==MENU_METERS?1:GetMenuItemID(m,0)==1?0:2;
    if(popupReenter){
        popupReenter=0;
        proc(owner,WM_CONTEXTMENU,(WPARAM)owner,MAKELPARAM(x,y));
    }
    int cmd=nextCommand;nextCommand=0;return cmd;
}
static void fixture(int count,int light,double factor){
    if(window)DestroyWindow(window);
    if(panel)DestroyWindow(panel);
    window=CreateWindowW(L"STATIC",L"Hidden popup fixture",WS_POPUP,-980,-140,900,400,NULL,NULL,NULL,NULL);
    panel=CreateWindowW(L"STATIC",L"Hidden editor fixture",WS_POPUP,0,0,652,610,NULL,NULL,NULL,NULL);
    dpi=factor;opt=defaults;opt.light=light;opt.zoom=100;panelScale=factor;fonts();
    work=INITIAL_WORKSPACE;style=automatic;display=FIXED_DISPLAY;dynamics=DEFAULT_DYNAMICS;
    layout=(Arrangement){.shape=ACROSS};options=standard;mode=SPECTRUM;opt.meters=0;
    meterCount=count;for(int i=0;i<count;i++)meterList[i]=i;commitOrder();dropLegacyDock();dockOpaque=dockPersist=0;
    gradientClearAll();gradientPreviewClose();gradientOpaque=0;picking=0;dirty=pressed=locked=0;
    keyboardTools=showHandle=expanded=snapGrid=mainKeyFocus=0;mainMenuFocus=mainClickMeter=-1;
    popupCount=popupType=popupModal=popupReleased=nextCommand=0;localCapture=NULL;
    arrange(900,400);
}
static void click(UINT msg,POINT p){proc(window,msg,0,MAKELPARAM(p.x,p.y));}
static void routes(void){
    fixture(2,0,1);
    POINT p={150,250},screen=p;ClientToScreen(window,&screen);
    click(WM_LBUTTONDOWN,p);
    ck("Left press and stationary hold do not enter any popup",pressed==1&&popupCount==0&&modalDepth==0&&localCapture==window);
    Sleep(35);click(WM_MOUSEMOVE,p);
    ck("Stationary held frame keeps popup closed",pressed==1&&popupCount==0);
    nextCommand=MENU_METERS+STEREO;click(WM_LBUTTONUP,p);arrange(900,400);
    ck("Released click enters one native checked-meter menu after capture release",
       popupCount==1&&popupType==1&&popupModal&&popupReleased&&!pressed&&!modalDepth&&
       (popupFlags&TPM_RETURNCMD)&&!(popupFlags&TPM_NONOTIFY)&&popupAt.x==screen.x&&popupAt.y==screen.y);
    ck("Returned meter command actually toggles one canonical ID",meterCount==3&&showing(STEREO)&&showing(SPECTRUM)&&showing(WAVEFORM)&&dirty);
    dirty=0;click(WM_RBUTTONUP,p);
    ck("Right button opens a single target menu at signed negative screen coordinate",
       popupCount==2&&popupType==0&&popupAt.x==screen.x&&popupAt.y==screen.y&&popupOwner==window&&!dirty);
    // Explicit WM_CONTEXTMENU must also accept a signed coordinate; keyboard
    // sentinel selects the pane rect, not stale physical cursor.
    mainMenuFocus=WAVEFORM;
    POINT expected;int id=windowMenuAnchor(window,MAKELPARAM(-1,-1),&expected);
    proc(window,WM_CONTEXTMENU,(WPARAM)window,MAKELPARAM(-1,-1));
    ck("Context keyboard anchor uses actual focused pane",id==WAVEFORM&&popupCount==3&&popupAt.x==expected.x&&popupAt.y==expected.y);
    proc(window,WM_KEYDOWN,VK_APPS,0);
    shiftDown=1;proc(window,WM_KEYDOWN,VK_F10,0);shiftDown=0;
    ck("Apps and Shift+F10 enter the same contextual menu once each",popupCount==5&&popupType==0&&!modalDepth);
    proc(window,WM_KEYDOWN,VK_TAB,0);proc(window,WM_KEYDOWN,VK_RIGHT,0);
    proc(window,WM_KEYDOWN,VK_RETURN,0);
    ck("Keyboard focus navigation and Enter opens visibility menu",popupCount==6&&popupType==1&&mainKeyFocus);
    proc(window,WM_KEYDOWN,VK_ESCAPE,0);
    // Cross actual system drag threshold: the C gesture owns the event.
    p=(POINT){150,250};click(WM_LBUTTONDOWN,p);
    click(WM_MOUSEMOVE,(POINT){p.x+40,p.y+20});
    click(WM_LBUTTONUP,(POINT){p.x+40,p.y+20});
    ck("Drag release cannot accidentally invoke the left-click menu",popupCount==6);
    click(WM_LBUTTONDOWN,p);proc(window,WM_CAPTURECHANGED,0,0);click(WM_LBUTTONUP,p);
    ck("Lost capture disarms click",popupCount==6);
    click(WM_LBUTTONDOWN,p);proc(window,WM_CANCELMODE,0,0);click(WM_LBUTTONUP,p);
    ck("Cancel mode disarms click",popupCount==6);
    click(WM_LBUTTONDOWN,p);proc(window,WM_KEYDOWN,VK_ESCAPE,0);click(WM_LBUTTONUP,p);
    ck("Escape disarms click",popupCount==6&&localCapture==NULL&&!pressed);
    // One remaining visible meter may not be hidden, including a stale command.
    fixture(1,0,1);HMENU m=createQuickMenu(SPECTRUM);
    UINT state=GetMenuState(m,MENU_METERS+SPECTRUM,MF_BYCOMMAND);
    ck("Final visible meter checked and disabled in main menu",(state&MF_CHECKED)&&(state&MF_GRAYED));
    destroyMeterMenu(m);
    dirty=0;ck("Stale last-hide command does not dirty or remove the last pane",
       !applyMeterMenu(SPECTRUM,MENU_METERS+SPECTRUM)&&meterCount==1&&!dirty);
    ck("Native visibility command adds previously hidden ID",applyMeterMenu(SPECTRUM,MENU_METERS+LONG_TRACE)&&showing(LONG_TRACE)&&meterCount==2);
    ck("Native visibility command removes exact ID",applyMeterMenu(SPECTRUM,MENU_METERS+LONG_TRACE)&&meterCount==1&&!showing(LONG_TRACE));
}
static void heldContextKeys(POINT p) {
    click(WM_RBUTTONUP,p);
    POINT screen=p;ClientToScreen(window,&screen);
    proc(window,WM_CONTEXTMENU,(WPARAM)window,MAKELPARAM(screen.x,screen.y));
    proc(window,WM_CONTEXTMENU,(WPARAM)window,MAKELPARAM(-1,-1));
    proc(window,WM_KEYDOWN,VK_APPS,0);
    shiftDown=1;proc(window,WM_KEYDOWN,VK_F10,0);shiftDown=0;
    keyboardTools=1;proc(window,WM_KEYDOWN,VK_RETURN,0);keyboardTools=0;
}
static void gesturePopupIsolation(void) {
    fixture(2,0,1);
    POINT p={150,250};DTVState before=dockTree;
    click(WM_LBUTTONDOWN,p);heldContextKeys(p);
    ck("All context/keyboard popup routes consume while a left press owns capture",
       !popupCount&&pressed==1&&dragGesture&&localCapture==window&&!modalDepth&&dtv_equal(&before,&dockTree));
    click(WM_LBUTTONUP,p);
    ck("The original held click releases into exactly one visibility popup",popupCount==1&&popupType==1&&!pressed&&!localCapture&&!modalDepth);
    // A dock drag retains the exact plan, including a context chord midway.
    fixture(2,0,1);
    POINT q={650,250};
    click(WM_LBUTTONDOWN,p);click(WM_MOUSEMOVE,q);
    DTPPlan plan=dragPlan;
    ck("Fixture has a valid dock plan",pressed==2&&dragPlanValid);
    heldContextKeys(q);
    ck("Context chord leaves the original active dock plan intact",!popupCount&&pressed==2&&dragPlanValid&&
       localCapture==window&&dtv_equal(&plan.tree.next,&dragPlan.tree.next)&&!modalDepth);
    click(WM_LBUTTONUP,q);arrange(900,400);
    ck("Dock completion commits exactly once and never opens popup",!popupCount&&dtv_equal(&plan.tree.next,&dockTree)&&!pressed&&!localCapture);
    fixture(2,0,1);
    POINT divider={dockGeom.divider[0].at,220},target={divider.x+70,220};
    click(WM_LBUTTONDOWN,divider);click(WM_MOUSEMOVE,target);plan=dragPlan;
    heldContextKeys(target);
    ck("Context chord cannot nest a popup during divider resizing",
       !popupCount&&pressed==3&&dragPlanValid&&localCapture==window&&dtv_equal(&plan.tree.next,&dragPlan.tree.next));
    click(WM_LBUTTONUP,target);arrange(900,400);
    ck("Divider release commits its own plan only",!popupCount&&dtv_equal(&plan.tree.next,&dockTree)&&!localCapture&&!pressed);
    // Other explicit cancellation/boundary events leave no pending popup.
    for(int reason=0;reason<5;reason++){
        fixture(2,0,1);before=dockTree;
        click(WM_LBUTTONDOWN,p);heldContextKeys(p);
        if(reason==0)proc(window,WM_KEYDOWN,VK_ESCAPE,0);
        if(reason==1){localCapture=NULL;proc(window,WM_CAPTURECHANGED,0,0);}
        if(reason==2)proc(window,WM_CANCELMODE,0,0);
        if(reason==3)proc(window,WM_SIZE,SIZE_RESTORED,MAKELPARAM(900,400));
        if(reason==4){RECT r;GetWindowRect(window,&r);proc(window,WM_DPICHANGED,MAKEWPARAM(96,96),(LPARAM)&r);}
        click(WM_LBUTTONUP,p);
        ck("Cancel/size/DPI boundary disarms popup and leaves canonical tree",!popupCount&&!pressed&&!localCapture&&dtv_equal(&before,&dockTree));
        click(WM_RBUTTONUP,p);
        ck("An idle right-click works again after gesture cancellation",popupCount==1&&popupType==0);
    }
    fixture(2,0,1);localCapture=panel;
    heldContextKeys(p);
    ck("A captured settings/editor gesture also prevents popup",!popupCount&&localCapture==panel);
    localCapture=NULL;
    proc(window,WM_ENTERSIZEMOVE,0,0);
    heldContextKeys(p);
    ck("Native move/resize suppresses app popup without ending modal heartbeat",
       !popupCount&&nativeMoveLoop&&modalDepth>0);
    proc(window,WM_EXITSIZEMOVE,0,0);
    popupReenter=1;
    click(WM_RBUTTONUP,p);
    ck("An active menu consumes reentrant WM_CONTEXTMENU, then returns to idle",
       popupCount==1&&!popupReenter&&!modalDepth&&!nativeMoveLoop);
}
static void pickerRoutes(void){
    fixture(2,0,1);
    work.paint[WAVEFORM]=(Paint){FROST,0};pickerBegin(WAVEFORM,1);
    pickerAdd(811);unsigned i=picker.index;
    int x=pickerX(i),pos=pickerPosition(i);
    int dx=GetSystemMetricsForDpi(SM_CXDRAG,GetDpiForWindow(panel));
    CsgDraft prior=gradientDraft;
    pickerClick(x-1,94);pickerMove(x-1,94);pickerRelease();
    ck("Marker selection click at offset preserves exact original per-mille",pickerPosition(i)==pos&&!memcmp(&prior,&gradientDraft,sizeof prior));
    pickerClick(x-1,94);pickerMove(x-1+max(0,dx-1),94);pickerRelease();
    ck("Subthreshold motion preserves marker position",pickerPosition(i)==pos);
    pickerClick(x-2,94);pickerMove(x-2-25,94);
    ck("Crossed threshold moves by relative delta with press offset kept",
       picker.stopMoving&&pickerPosition(i)==pos+(int)round(-25*1000./449));
    pickerMove(x-2,94);
    ck("Drag round trip returns bit-exact stop",pickerPosition(i)==pos);
    pickerMove(x-2-35,94);panelProc(panel,WM_CAPTURECHANGED,0,0);
    ck("Capture lost cancels only marker drag, preserves pre-gesture draft",
       pickerPosition(i)==pos&&!picker.drag&&!memcmp(&prior,&gradientDraft,sizeof prior));
    pickerClick(x,94);pickerMove(x-30,94);pickerRelease();
    ck("Normal release retains valid intentional movement",pickerPosition(i)==pos+(int)round(-30*1000./449));
    pickerFlip();int current=pickerPosition(i);x=pickerX(i);
    pickerClick(x+1,94);pickerMove(x+1+20,94);pickerRelease();
    ck("Relative drag is correct in reversed coordinates",pickerPosition(i)==current+(int)round(20*1000./449));
    current=pickerPosition(i);pickerStep(1);pickerStep(-1);
    ck("Previous and Next select only, position unchanged",pickerPosition(i)==current);
    pickerKey(VK_ESCAPE);
    ck("Esc closes draft, leaves original stock direction and color",!picking&&work.paint[WAVEFORM].palette==FROST&&!work.paint[WAVEFORM].reverse);
    // Saved global custom remains a separate editor from current stock.
    opt.palette=EMBER-1;style.useMid=0;opt.start=RGB(15,25,35);opt.end=RGB(90,100,110);
    Settings old=opt;Visual v=style;CsgBank bank=gradientBank;
    pickerBegin(CSG_GLOBAL,1);ck("Custom editor is explicit saved custom, not stock clone",gradientDraft.value.stop[0].color==old.start&&gradientDraft.value.count==2);
    pickerClose(1);
    ck("Shared custom no-op preserves selected stock and prior custom",!memcmp(&old,&opt,sizeof old)&&!memcmp(&v,&style,sizeof v)&&!memcmp(&bank,&gradientBank,sizeof bank));
    pickerBegin(CSG_GLOBAL,1);pickerAdd(370);pickerClose(0);
    ck("Shared custom Cancel preserves saved data and selected stock",!memcmp(&old,&opt,sizeof old)&&!memcmp(&v,&style,sizeof v)&&!memcmp(&bank,&gradientBank,sizeof bank));
}
// Actual USER32 measurement, not a fabricated MEASUREITEMSTRUCT. A hidden
// ordinary menu-bar owner forces native layout without opening a popup or
// activating any window. Popup height and focus remain physical UI checks.
static int barMeasureCalls,barHandled,barWidth,barHeight,barPanel;
static LRESULT CALLBACK hiddenMenuBarProc(HWND h,UINT m,WPARAM w,LPARAM l){
    if(m==WM_MEASUREITEM){
        MEASUREITEMSTRUCT *q=(MEASUREITEMSTRUCT*)l;
        barMeasureCalls++;
        LRESULT result=barPanel?panelProc(h,m,w,l):proc(h,m,w,l);
        barHandled=result==TRUE;barWidth=q->itemWidth;barHeight=q->itemHeight;
        return result;
    }
    return DefWindowProcW(h,m,w,l);
}
static void nativeMeasurement(int light,double factor){
    WNDCLASSW wc={.lpfnWndProc=hiddenMenuBarProc,.hInstance=GetModuleHandleW(NULL),.lpszClassName=L"CompactHiddenMenuMeasure"};
    RegisterClassW(&wc);
    for(int owner=0;owner<2;owner++){
        HWND h=CreateWindowW(wc.lpszClassName,L"Hidden measurement",WS_OVERLAPPEDWINDOW,
                            0,0,900,400,NULL,NULL,wc.hInstance,NULL);
        barPanel=owner;barMeasureCalls=barHandled=barWidth=barHeight=0;
        HMENU m=CreateMenu();
        AppendMenuA(m,MF_STRING|MF_CHECKED,10+EMBER,"&Ember");
        attachMenuRamp(m,SPECTROGRAM,(Paint){EMBER,1});
        styleNativeMenu(m);
        char title[64]={0};
        MENUITEMINFOA a={.cbSize=sizeof a,.fMask=MIIM_FTYPE|MIIM_BITMAP|MIIM_DATA|MIIM_STATE|MIIM_STRING,
                         .dwTypeData=title,.cch=ARRAYSIZE(title)-1};
        int got=GetMenuItemInfoA(m,0,TRUE,&a);
        MenuItemVisual *v=visualItem(a.dwItemData);
        ck("Styled item has native string/state and owner-only ramp",
            got&&!a.hbmpItem&&(a.fType&MFT_OWNERDRAW)&&(a.fState&MFS_CHECKED)&&v&&v->ramp&&
            !strcmp(title,"&Ember")&&!strcmp(v->text,title));
        RECT r={0};int ok=h&&SetMenu(h,m)&&DrawMenuBar(h)&&GetMenuItemRect(h,m,0,&r);
        printf("USER32 hidden menu bar light=%d scale=%.1f owner=%s measure=%d handled=%d requested=%dx%d actual=%ldx%ld\n",
            light,factor,owner?"panel":"main",barMeasureCalls,barHandled,barWidth,barHeight,r.right-r.left,r.bottom-r.top);
        ck("Actual hidden USER32 layout dispatches owner measurement and observes requested width",
            ok&&v&&!IsWindowVisible(h)&&barMeasureCalls>0&&barHandled&&barWidth>=menuPx(v->skin,205)&&
            barHeight==menuPx(v->skin,30)&&r.right-r.left>=barWidth);
        if(h)SetMenu(h,NULL);destroyMeterMenu(m);if(h)DestroyWindow(h);
    }
}
static void paletteRowCheck(HMENU menu,int pos){
    MENUITEMINFOA a={.cbSize=sizeof a,.fMask=MIIM_DATA|MIIM_FTYPE|MIIM_BITMAP|MIIM_STATE};
    if(!GetMenuItemInfoA(menu,pos,TRUE,&a)||a.fType&MFT_SEPARATOR)return;
    MenuItemVisual *v=visualItem(a.dwItemData);BITMAP ramp={0};
    int ok=v&&!a.hbmpItem&&v->ramp&&GetObject(v->ramp,sizeof ramp,&ramp);
    MEASUREITEMSTRUCT ms={.CtlType=ODT_MENU,.itemData=a.dwItemData};
    if(!ok||!panelProc(panel,WM_MEASUREITEM,0,(LPARAM)&ms)){
        ck("Palette row uses complete owner-measure path",0);return;
    }
    BITMAPINFO bi={0};bi.bmiHeader=(BITMAPINFOHEADER){sizeof(BITMAPINFOHEADER),ms.itemWidth,-(LONG)ms.itemHeight,1,32,BI_RGB};
    uint32_t *bits=NULL;HBITMAP target=CreateDIBSection(NULL,&bi,DIB_RGB_COLORS,(void**)&bits,NULL,0);
    HDC d=CreateCompatibleDC(NULL),src=CreateCompatibleDC(NULL);
    HGDIOBJ old=SelectObject(d,target);
    DRAWITEMSTRUCT dr={.CtlType=ODT_MENU,.itemAction=ODA_DRAWENTIRE,.itemState=ODS_SELECTED|(a.fState&MFS_CHECKED?ODS_CHECKED:0),
        .hDC=d,.rcItem={0,0,ms.itemWidth,ms.itemHeight},.itemData=a.dwItemData};
    ok=bits&&panelProc(panel,WM_DRAWITEM,0,(LPARAM)&dr)==TRUE;GdiFlush();
    HGDIOBJ oldSrc=SelectObject(src,v->ramp);
    int x=ms.itemWidth-menuPx(v->skin,10)-ramp.bmWidth,y=(ms.itemHeight-ramp.bmHeight)/2;
    ok&=x>menuPx(v->skin,58)&&y>=0&&x+ramp.bmWidth<=ms.itemWidth&&y+ramp.bmHeight<=ms.itemHeight;
    int glyph=0,label=0,check=0;
    if(ok){
        uint32_t bg=pixelValue(menuFace(v->skin,1));
        for(int yy=0;yy<ramp.bmHeight;yy++)for(int xx=0;xx<ramp.bmWidth;xx++)
            ok&=(bits[(y+yy)*ms.itemWidth+x+xx]&0xffffff)==pixelValue(GetPixel(src,xx,yy));
        for(unsigned yy=0;yy<ms.itemHeight;yy++){
            for(int xx=menuPx(v->skin,23);xx<menuPx(v->skin,40);xx++)glyph+=(bits[yy*ms.itemWidth+xx]&0xffffff)!=bg;
            for(int xx=menuPx(v->skin,48);xx<x-menuPx(v->skin,8);xx++)label+=(bits[yy*ms.itemWidth+xx]&0xffffff)!=bg;
            for(int xx=menuPx(v->skin,5);xx<menuPx(v->skin,20);xx++)check+=(bits[yy*ms.itemWidth+xx]&0xffffff)!=bg;
        }
        ok&=glyph>0&&label>0&&(!(a.fState&MFS_CHECKED)||check>0);
    }
    SelectObject(src,oldSrc);DeleteDC(src);SelectObject(d,old);DeleteDC(d);DeleteObject(target);
    ck("Every palette option draws text, icon and exact ramp; checked row is distinguishable",ok);
}
static void menuChecks(int light,double scaleFactor,int warmup){
    fixture(8,light,scaleFactor);
    DWORD before=GetGuiResources(GetCurrentProcess(),GR_GDIOBJECTS);
    HMENU undrawn=createMeterMenu(WAVEFORM);destroyMeterMenu(undrawn);
    ck("Undrawn menu creation/disposal returns all GDI and style resources",
       !menuSkins&&!menuItems&&GetGuiResources(GetCurrentProcess(),GR_GDIOBJECTS)==before);
    for(int k=0;k<8;k++){
        HMENU m=createMeterMenu(k);
        MenuSkin *s=menuSkin(m);
        ck("Each target menu is native owner-drawn with strings",s&&s->light==light&&s->factor==scaleFactor);
        MENUITEMINFOA info={.cbSize=sizeof info,.fMask=MIIM_DATA|MIIM_FTYPE|MIIM_BITMAP|MIIM_SUBMENU};
        ck("Applied palette root has actual ramp and native submenu",
           GetMenuItemInfoA(m,2,TRUE,&info)&&!info.hbmpItem&&info.hSubMenu&&(info.fType&MFT_OWNERDRAW)&&
           visualItem(info.dwItemData)&&visualItem(info.dwItemData)->ramp);
        HMENU palettes=info.hSubMenu;MENUITEMINFOA edit={.cbSize=sizeof edit,.fMask=MIIM_SUBMENU|MIIM_DATA|MIIM_BITMAP};
        ck("Gradient direct command is one item, not nested edit submenu",
           GetMenuItemInfoA(palettes,31,FALSE,&edit)&&!edit.hSubMenu&&!edit.hbmpItem&&
           visualItem(edit.dwItemData)&&visualItem(edit.dwItemData)->ramp);
        for(int row=0;row<GetMenuItemCount(palettes);row++)paletteRowCheck(palettes,row);
        for(int row=0;row<GetMenuItemCount(m);row++){
            MENUITEMINFOA a={.cbSize=sizeof a,.fMask=MIIM_DATA|MIIM_STATE|MIIM_FTYPE};
            if(!GetMenuItemInfoA(m,row,TRUE,&a)||a.fType&MFT_SEPARATOR)continue;
            MEASUREITEMSTRUCT ms={.CtlType=ODT_MENU,.itemData=a.dwItemData};
            int ok=proc(window,WM_MEASUREITEM,0,(LPARAM)&ms)==TRUE&&ms.itemWidth>0&&ms.itemHeight==menuPx(s,30);
            BITMAPINFO bi={0};bi.bmiHeader=(BITMAPINFOHEADER){sizeof(BITMAPINFOHEADER),ms.itemWidth,-(LONG)ms.itemHeight,1,32,BI_RGB};
            uint32_t *bits=NULL;HBITMAP bitmap=CreateDIBSection(NULL,&bi,DIB_RGB_COLORS,(void**)&bits,NULL,0);
            HDC d=CreateCompatibleDC(NULL);HGDIOBJ old=SelectObject(d,bitmap);
            DRAWITEMSTRUCT dr={.CtlType=ODT_MENU,.itemAction=ODA_DRAWENTIRE,.itemState=ODS_SELECTED,
                               .hDC=d,.rcItem={0,0,ms.itemWidth,ms.itemHeight},.itemData=a.dwItemData};
            ok&=proc(window,WM_DRAWITEM,0,(LPARAM)&dr)==TRUE;GdiFlush();
            uint32_t face=pixelValue(menuFace(s,1));int diff=0;
            if(bits){for(unsigned i=0;i<ms.itemWidth*ms.itemHeight;i++)diff+=(bits[i]&0xffffff)!=face;ok&=(bits[0]&0xffffff)==face&&diff>0;}else ok=0;
            // High contrast and disabled state via exact drawing path; OS HC
            // configuration is not changed, just this isolated skin fixture.
            int oldHC=s->contrast;s->contrast=1;dr.itemState=ODS_DISABLED|ODS_NOACCEL|ODS_NOFOCUSRECT;
            ok&=drawNativeMenu(&dr);GdiFlush();
            ok&=(bits[0]&0xffffff)==pixelValue(GetSysColor(COLOR_MENU));s->contrast=oldHC;
            SelectObject(d,old);DeleteDC(d);DeleteObject(bitmap);
            ck("Native WM_MEASUREITEM/DRAWITEM selected and high contrast row",ok);
        }
        destroyMeterMenu(m);
    }
    nativeMeasurement(light,scaleFactor);
    HMENU quick=createQuickMenu(WAVEFORM);
    int good=1;
    for(int i=0;i<MODE_COUNT;i++){
        MENUITEMINFOA a={.cbSize=sizeof a,.fMask=MIIM_STATE|MIIM_DATA|MIIM_FTYPE};
        good&=GetMenuItemInfoA(quick,MENU_METERS+i,FALSE,&a)&&(a.fState&MFS_CHECKED)&&visualItem(a.dwItemData);
    }
    ck("All eight visibility checkmarks carry existing IDs",good);
    LRESULT mnemonic=proc(window,WM_MENUCHAR,MAKEWPARAM('W',0),(LPARAM)quick);
    ck("Owner-draw mnemonic W executes matching native row",HIWORD(mnemonic)==MNC_EXECUTE&&LOWORD(mnemonic)==WAVEFORM);
    destroyMeterMenu(quick);
    DWORD after=GetGuiResources(GetCurrentProcess(),GR_GDIOBJECTS);
    printf("GDI theme %d scale %.1f before %lu after %lu skins %p items %p\n",light,scaleFactor,(unsigned long)before,(unsigned long)after,menuSkins,menuItems);
    if(warmup)ck("Cold drawing initializes graphics; all owned style records are freed",!menuSkins&&!menuItems);
    else ck("Repeated menu draws return to warmed GDI resource baseline",!menuSkins&&!menuItems&&after==before);
}
int main(void){
    QueryPerformanceFrequency(&frequency);
    routes();gesturePopupIsolation();pickerRoutes();
    menuChecks(0,1,1); // Record first Windows draw initialization separately.
    for(int light=0;light<2;light++)for(int scale=2;scale<=4;scale++)menuChecks(light,scale*.5,0);
    printf("%d hidden menu/picker checks, %d failures\n",checks,bad);
    return bad!=0;
}
