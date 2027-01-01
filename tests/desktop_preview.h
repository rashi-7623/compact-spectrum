
#include <shellapi.h>
#include "../desktop_native.h"
static UINT taskCreated;
static NOTIFYICONDATAW tray;
static int trayRegistered,deskPending,deskMainHidden;
#ifdef COMPACT_DESKTOP_MOCK_TEST
static int deskWasVisible,deskExitRequested,deskRestoreExplicit;
static ULONGLONG checkDesktop;
#endif
static const char desktopUnavailable[]="Desktop unavailable: real desktop safety has not been verified.";
static const char *desktopHint;
static ULONGLONG desktopNoticeUntil;
static void trayAdd(void) {
    tray.cbSize = sizeof tray;
    tray.hWnd = window;
    tray.uID = 1;
    tray.uFlags = NIF_MESSAGE | NIF_ICON | NIF_TIP;
    tray.uCallbackMessage = WM_APP + 1;
    tray.hIcon = LoadIconW(GetModuleHandleW(NULL), MAKEINTRESOURCEW(101));
    lstrcpyW(tray.szTip, L"Compact Spectrum | Click for settings");
    trayRegistered=Shell_NotifyIconW(NIM_ADD, &tray);
}
#ifdef COMPACT_DESKTOP_MOCK_TEST
static void desktopSetOpacity(int value){
    if(desktopLink.s){InterlockedExchange(&desktopLink.s->opacity,value);SetEvent(desktopLink.frame);}
}
static int desktopRecoveryAvailable(void){
    // The potentially blocking shell icon-rectangle query is made by the
    // bounded renderer process, never from the capture/controls main loop.
    return trayRegistered&&hotkeyRegistered;
}
static void desktopUnlockHotkey(void){
    if(hotkeyRegistered)UnregisterHotKey(window,42);
    hotkeyRegistered=0;
}
static void desktopPaintState(void){
    expanded=0;repaint=resetGraph=1;dockGeomValid=0;
    if(panel)InvalidateRect(panel,NULL,FALSE);
}
static void desktopShowNormal(int userRequested){
    if(deskMainHidden&&!deskWasVisible){deskMainHidden=0;return;} // owned hidden fixture / originally hidden state
    if(deskMainHidden&&deskWasVisible&&(userRequested||!IsIconic(window))){
        // Explicit Window requests may restore an iconic window, never steal
        // the foreground. Automatic rollback respects Win+D's iconic state.
        ShowWindow(window,SW_SHOWNOACTIVATE);
        if(IsWindowVisible(window)&&!IsIconic(window))deskMainHidden=0;
    }
}
static void desktopStop(const char *hint,int explicitReturn){
    if(hint)desktopHint=hint;
    deskRestoreExplicit|=explicitReturn||(desktopLink.s&&desktopLink.s->trialDeadline);
    if(desktopLink.s){FLOW("desktop_stop",deRead(&desktopLink.s->stage),deRead(&desktopLink.s->status));deStop(&desktopLink);}
    // Presentation and new writes stop immediately. The independent process
    // must exit and its own child must disappear before controls can reattach.
    if(locked){locked=0;desktopPaintState();changed();}
    deskPending=0;
    if(panel)InvalidateRect(panel,NULL,FALSE);
}
static void desktopInvalidate(void){
    if(locked||deskPending)desktopStop("Desktop changed. Reopen Window from the tray; choose Desktop again to retry.",0);
}
static void desktopRestoreSavedRequest(void){
    if(restoreLock){restoreLock=0;desktopHint="Saved Desktop request kept in Window; choose Desktop to verify the host.";changed();}
}
static void desktopShutdown(void){
    if(desktopLink.s)deStop(&desktopLink);
    // Final process teardown closes only the owned job. The renderer cannot
    // outlive this job; normal user Exit uses the async ACK path first.
    deCloseLink(&desktopLink);desktopUnlockHotkey();locked=deskPending=0;
}
static int desktopDeferExit(void){
    if(!desktopLink.process)return 0;
    deskExitRequested=1;desktopStop(NULL,0);return 1;
}
static void updateDesktop(void){
    DesktopLink *l=&desktopLink;if(!l->process)return;
    ULONGLONG now=GetTickCount64();
    // Independent parent deadline; evaluated even if the renderer already
    // expired and exited. This is confined to the explicit small trial.
    if(!l->stopAt&&l->s&&deTrialExpired(l->s))
        desktopStop("Timed Desktop trial completed. Returning to Window.",1);
    if(l->stopAt||WaitForSingleObject(l->process,0)==WAIT_OBJECT_0){
        DesktopShared *s=l->s;
        if(!l->stopAt)desktopStop("Desktop renderer stopped. Use the tray to return to Window.",0);
        if(dePollExit(l)){
            int requested=deskRestoreExplicit,reason=s?deRead(&s->reason):E1_ADAPTER_ERROR;
            if(requested||reason==E1_RECOVERY_MISSING||!trayRegistered)desktopShowNormal(requested);
            int restored=s&&deMainUnmodified(s)&&trayRegistered&&(!requested||!deskMainHidden);
            int forced=l->terminating||l->blocked;
            FLOW("desktop_exit",s?deRead(&s->stage):0,reason);FLOW("desktop_cleanup",forced,restored);
            deCloseLink(l);deskRestoreExplicit=0;deskPending=locked=0;
            if(!restored){desktopShowNormal(0);l->blocked=1;desktopHint="Desktop recovery could not be verified. Reattachment is disabled until restart.";}
            else if(forced)desktopHint="Renderer stopped at deadline. Window is available; restart to retry.",l->blocked=1;
            else if(requested)desktopHint="Window mode restored.";
            else if(reason==E1_DPI_MISMATCH||reason==E1_MONITOR_UNPROVEN)desktopHint="Desktop requires a matching DPI on one monitor. Window kept.";
            else if(reason==E1_RECOVERY_MISSING)desktopHint="Desktop recovery route was lost. Window kept.";
            else if(reason!=E1_USER_UNLOCK)desktopHint="Desktop host or renderer verification failed. Window remains available.";
            // On a non-user failure keep the existing recovery hotkey only
            // while the main is still hidden. Win+D must not force it forward.
            if(!deskMainHidden)desktopUnlockHotkey();
            desktopPaintState();changed();
            if(deskExitRequested){deskExitRequested=0;PostMessageW(window,WM_CLOSE,0,0);}
        }else if(l->blocked){
            desktopHint="Desktop cleanup is unconfirmed. Reattachment is disabled until restart.";
            desktopShowNormal(0);if(panel)InvalidateRect(panel,NULL,FALSE);
        }
        return;
    }
    DesktopShared *s=l->s;LONG status=deRead(&s->status);
    if(status==DE_STOPPING||status==DE_FAILED||status==DE_DONE||now-deHeartbeat(s)>(locked?1000:1750)){
        desktopStop("Desktop host or renderer could not be verified. Use tray / Ctrl+Alt+M for Window.",0);return;
    }
    if(now>=checkDesktop){
        checkDesktop=now+250;
        if(!desktopRecoveryAvailable()||!deMainUnmodified(s)){
            InterlockedExchange(&s->recovery,0);
            desktopStop("Desktop recovery route or Window state changed; choose Window from the tray.",0);return;
        }
    }
    if(deskPending&&status==DE_ACTIVE&&!modalDepth){
        // The child already verified exact Z, bounds and visibility. The
        // original main is hidden, never resized or reparented.
        monitorRect=(RECT){s->target.l,s->target.t,s->target.r,s->target.b};
        FLOW("desktop_active",s->w,s->h);locked=1;deskPending=0;deskMainHidden=1;
        ShowWindow(window,SW_HIDE);desktopPaintState();changed();
        desktopHint="Behind icons. Tray / Ctrl+Alt+M returns to Window.";
    }
}
#else
static void desktopSetOpacity(int value){(void)value;}
static void desktopStop(const char *hint,int explicitReturn){
    (void)hint;(void)explicitReturn;
    locked=deskPending=deskMainHidden=0;
}
static void desktopInvalidate(void){}
static void desktopRestoreSavedRequest(void){
    if(restoreLock){restoreLock=0;desktopHint=desktopUnavailable;changed();}
}
static void desktopShutdown(void){locked=deskPending=deskMainHidden=0;}
static int desktopDeferExit(void){return 0;}
static void updateDesktop(void){
    if(desktopNoticeUntil&&GetTickCount64()>=desktopNoticeUntil){
        desktopNoticeUntil=0;repaint=1;
    }
}
#endif
// All public and legacy routes are closed, including test builds' ordinary UI.
// Only the owned mock fixtures call the experimental adapter directly.
static void setLock(int value){
#ifdef COMPACT_DESKTOP_MOCK_TEST
    if(!value&&desktopLink.process){desktopStop(NULL,1);return;}
#endif
    if(value){
        desktopHint=desktopUnavailable;
        desktopNoticeUntil=GetTickCount64()+3000;
    }else{
        desktopNoticeUntil=0;
        desktopHint=NULL;
    }
    repaint=1;
    if(panel)InvalidateRect(panel,NULL,FALSE);
}
static void changeMode(int m) {
    dockReplacePrimary(m);
    paused = 0;
    wasSilent = 0;
    resetGraph = 1;
    repaint = 1;
    changed();
    if (panel) InvalidateRect(panel, NULL, FALSE);
}
static void shortcutMode(int id) {
    if (id != LEVELS) {
        changeMode(id);
        return;
    }
    flipMeter(LEVELS);
    changed();
    if (panel) InvalidateRect(panel, NULL, FALSE);
}
static void trayMenu(void) {
    HMENU menu = CreatePopupMenu();
    POINT p;
    GetCursorPos(&p);
    AppendMenuA(menu, MF_STRING, 1, "Settings...");
    AppendMenuA(menu, MF_STRING | MF_GRAYED, 2, "Desktop unavailable");
    AppendMenuA(menu, MF_SEPARATOR, 0, NULL);
    for (int i = 0; i < MODE_COUNT; i++)
        AppendMenuA(menu, MF_STRING | ((i == LEVELS ? opt.meters : (int)mode == i) ? MF_CHECKED : 0), 10 + i,
                    i == LEVELS ? "RMS && Peak" : modes[i]);
    AppendMenuA(menu, MF_SEPARATOR, 0, NULL);
    AppendMenuA(menu, MF_STRING, 3, "Exit");
    SetForegroundWindow(panel && IsWindowVisible(panel) ? panel : window);
    int k = modalPopup(menu, TPM_RETURNCMD | TPM_RIGHTBUTTON, p.x, p.y, 0, window, NULL);
    DestroyMenu(menu);
    PostMessageW(window, WM_NULL, 0, 0);
    if (k == 1) openPanel();
    if (k == 2) setLock(!(locked||deskPending||deskMainHidden));
    if (k == 3) PostMessageW(window,WM_CLOSE,0,0);
    if (k >= 10 && k < 10 + MODE_COUNT) shortcutMode(k - 10);
}
