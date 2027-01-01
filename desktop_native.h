#pragma once
/* Desktop renderer process, not the main/control window. Only a currently
 * verified raised-desktop topology is eligible; never repair Explorer.
 * Test builds can substitute an explicitly owned hidden parent fixture.
 * Real shell attachment is never reachable from COMPACT_UI_TEST. */
#include <shellapi.h>

// Release candidates do not contain an Explorer attachment adapter.
// The sole adapter below is compiled only in explicitly owned mock fixtures.
#if defined(COMPACT_DESKTOP_MOCK_TEST) && !defined(COMPACT_UI_TEST)
#error Desktop mock renderer is test-only
#endif
#ifdef COMPACT_DESKTOP_MOCK_TEST
#include "desktop_policy.h"
enum { DE_STARTING=1, DE_ACTIVE, DE_STOPPING, DE_DONE, DE_FAILED };
enum { DE_FREE, DE_WRITING, DE_READY, DE_READING };
#define DE_MAGIC UINT64_C(0x43534445534b3032) // private IPC layout v2 (trial deadline)
typedef struct {
    volatile LONG state; volatile LONG64 sequence;
} DesktopSlot;
typedef struct {
    uint64_t magic,ticket,trialDeadline;
    uint32_t parentPid,w,h;
    uint64_t mainWindow;volatile LONG64 childWindow;
    E1Rect target,mainRect;
    uint32_t mainStyle,mainEx;
    volatile LONG status,reason,stage,cancel,recovery,opacity,frames,missed;
    volatile LONG64 heartbeat,presented;
    DesktopSlot slot[2];
#ifdef COMPACT_DESKTOP_MOCK_TEST
    uint64_t mockRoot;volatile LONG mockStall,mockFirstPixel,mockLastPixel;
#endif
} DesktopShared;
typedef struct {
    HANDLE process,job,mapping,stop,frame;
    DesktopShared *s;
    ULONGLONG stopAt;
    int terminating,blocked;
    uint64_t seq;
} DesktopLink;
static DesktopLink desktopLink;
static const WCHAR deRenderClass[]=L"CompactSpectrumDesktopRender";
static inline E1Rect deRect(RECT r){return (E1Rect){r.left,r.top,r.right,r.bottom};}
static inline HWND deHwnd(E1Id id){return (HWND)(uintptr_t)id;}
static inline E1Id deId(HWND h){return (E1Id)(uintptr_t)h;}
static LONG deRead(volatile LONG *v){return InterlockedCompareExchange(v,0,0);}
static ULONGLONG deHeartbeat(DesktopShared *s){return (ULONGLONG)InterlockedCompareExchange64(&s->heartbeat,0,0);}
static int deBytes(unsigned w,unsigned h,size_t *out){
    if(w<100||h<70||w>3840||h>2160||(uint64_t)w*h>8294400)return 0;
    *out=sizeof(DesktopShared)+(size_t)w*h*8;return 1;
}
static uint32_t *dePixels(DesktopShared *s,int i){return (uint32_t*)((BYTE*)s+sizeof *s)+(size_t)i*s->w*s->h;}
static void dePulse(DesktopShared *s){InterlockedExchange64(&s->heartbeat,(LONG64)GetTickCount64());}
enum { DE_TRIAL_MS=18000 };
static int deTrialSmall(void){
    WCHAR value[8]={0};
    return GetEnvironmentVariableW(L"COMPACT_DESKTOP_TEST_SMALL",value,ARRAYSIZE(value))==1&&value[0]==L'1';
}
static int deTrialExpired(const DesktopShared *s){return s->trialDeadline&&GetTickCount64()>=s->trialDeadline;}
static int dePublish(DesktopLink *l,const uint32_t *pixels,int w,int h){
    if(!l->s||deRead(&l->s->status)!=DE_ACTIVE||deRead(&l->s->cancel)||w!=(int)l->s->w||h!=(int)l->s->h||!pixels)return 0;
    DesktopShared *s=l->s;
    // Sequence zero is uninitialized. Never wrap a ticket's signed atomic
    // counter: the next explicit authorized attachment has a fresh mailbox.
    if(l->seq>=(uint64_t)INT64_MAX||deTrialExpired(s)){
        InterlockedExchange(&s->cancel,1);SetEvent(l->stop);return 0;
    }
    for(int i=0;i<2;i++){
        LONG old=deRead(&s->slot[i].state);
        if((old==DE_FREE||old==DE_READY)&&InterlockedCompareExchange(&s->slot[i].state,DE_WRITING,old)==old){
            memcpy(dePixels(s,i),pixels,(size_t)w*h*4);
            InterlockedExchange64(&s->slot[i].sequence,(LONG64)++l->seq);
            InterlockedExchange(&s->slot[i].state,DE_READY);
            SetEvent(l->frame);return 1;
        }
    }
    InterlockedIncrement(&s->missed);return 0; // Never wait for the renderer.
}
static BOOL CALLBACK deMonitor(HMONITOR m,HDC dc,LPRECT r,LPARAM data){
    (void)m;(void)dc;(void)r;(*(unsigned*)data)++;return TRUE;
}
static int deMonitorArea(E1Rect *monitor,E1Rect *work,unsigned *count){
    *count=0;if(!EnumDisplayMonitors(NULL,NULL,deMonitor,(LPARAM)count)||*count!=1)return 0;
    HMONITOR m=MonitorFromPoint((POINT){0,0},MONITOR_DEFAULTTOPRIMARY);
    MONITORINFO info={sizeof info};
    if(!m||!GetMonitorInfoW(m,&info))return 0;
    *monitor=deRect(info.rcMonitor);*work=deRect(info.rcWork);return e1_contains(*monitor,*work);
}
static int deTarget(int margin,int small,E1Rect *target){
    E1Rect mon,work;unsigned count;
    if(!deMonitorArea(&mon,&work,&count))return 0;
    int pad=max(0,min(100,margin));work.l+=pad;work.t+=pad;work.r-=pad;work.b-=pad;
    // A diagnostic starts well inside the work area rather than covering it.
    if(small){int w=min(640,work.r-work.l),h=min(360,work.b-work.t);work.l+=(work.r-work.l-w)/2;work.t+=(work.b-work.t-h)/2;work.r=work.l+w;work.b=work.t+h;}
    size_t bytes;if(!e1_rect(work)||!deBytes(work.r-work.l,work.b-work.t,&bytes))return 0;
    *target=work;return 1;
}
static void deCloseLink(DesktopLink *l){
    if(l->s)UnmapViewOfFile(l->s);
    if(l->process)CloseHandle(l->process);
    if(l->job)CloseHandle(l->job);
    if(l->mapping)CloseHandle(l->mapping);
    if(l->stop)CloseHandle(l->stop);
    if(l->frame)CloseHandle(l->frame);
    *l=(DesktopLink){0};
}
static void deStop(DesktopLink *l){
    if(!l->s)return;
    InterlockedExchange(&l->s->cancel,1);SetEvent(l->stop);
    if(!l->stopAt)l->stopAt=GetTickCount64();
}
// Both graceful shutdown and bounded escalation are restricted to the job
// containing the one renderer created by us, never a name/PID search.
static int dePollExit(DesktopLink *l){
    if(!l->process)return 1;
    DWORD done=WaitForSingleObject(l->process,0);
    if(done==WAIT_OBJECT_0){
        HWND h=deHwnd((E1Id)InterlockedCompareExchange64((volatile LONG64*)&l->s->childWindow,0,0));
        DWORD pid=0;if(h)GetWindowThreadProcessId(h,&pid);
        if(h&&pid==GetProcessId(l->process)){l->blocked=1;return 0;}
        return 1;
    }
    if(done!=WAIT_TIMEOUT){l->blocked=1;return 0;}
    if(l->stopAt&&GetTickCount64()-l->stopAt>=1200&&!l->terminating){
        l->terminating=1;
        if(!TerminateJobObject(l->job,0xD310))l->blocked=1;
    }
    if(l->stopAt&&GetTickCount64()-l->stopAt>2000){
        l->blocked=1;
        if(l->job){CloseHandle(l->job);l->job=NULL;} // second, kernel-owned cleanup path
    }
    return 0;
}
static int deStart(DesktopLink *l,HWND main,E1Rect target,int alpha,uint64_t ticket
#ifdef COMPACT_DESKTOP_MOCK_TEST
                   ,HWND mockRoot
#endif
                   ){
    if(l->process||l->s||!ticket||!main)return 0;
    // Never provide a real shell or another process's HWND as a mock host.
    DWORD rootPid=0,mainPid=0;WCHAR rootName[128]={0};
    if(!mockRoot||!GetWindowThreadProcessId(mockRoot,&rootPid)||
       !GetWindowThreadProcessId(main,&mainPid)||
       rootPid!=GetCurrentProcessId()||mainPid!=rootPid||
       !GetClassNameW(mockRoot,rootName,ARRAYSIZE(rootName))||
       wcscmp(rootName,L"CompactE1MockRoot"))return 0;
    size_t bytes;if(!e1_rect(target)||!deBytes(target.r-target.l,target.b-target.t,&bytes))return 0;
    SECURITY_ATTRIBUTES inherit={sizeof inherit,NULL,TRUE};
    RECT mainRect;if(!GetWindowRect(main,&mainRect)||GetAncestor(main,GA_ROOT)!=main)return 0;
    l->mapping=CreateFileMappingW(INVALID_HANDLE_VALUE,&inherit,PAGE_READWRITE,0,(DWORD)bytes,NULL);
    l->stop=CreateEventW(&inherit,TRUE,FALSE,NULL);l->frame=CreateEventW(&inherit,FALSE,FALSE,NULL);
    HANDLE parent=NULL,jobQuery=NULL;
    if(!DuplicateHandle(GetCurrentProcess(),GetCurrentProcess(),GetCurrentProcess(),&parent,
                        SYNCHRONIZE|PROCESS_QUERY_LIMITED_INFORMATION,TRUE,0))goto fail;
    if(!l->mapping||!l->stop||!l->frame)goto fail;
    l->s=MapViewOfFile(l->mapping,FILE_MAP_ALL_ACCESS,0,0,bytes);if(!l->s)goto fail;
    DesktopShared *s=l->s;memset(s,0,sizeof *s);s->magic=DE_MAGIC;s->ticket=ticket;s->parentPid=GetCurrentProcessId();
    s->w=target.r-target.l;s->h=target.b-target.t;s->target=target;s->mainWindow=deId(main);s->mainRect=deRect(mainRect);
    s->mainStyle=(uint32_t)GetWindowLongPtrW(main,GWL_STYLE)&~(WS_VISIBLE|WS_MINIMIZE|WS_MAXIMIZE);
    s->mainEx=(uint32_t)GetWindowLongPtrW(main,GWL_EXSTYLE);
    s->opacity=alpha;s->recovery=1;s->status=DE_STARTING;dePulse(s);
    // Explicit isolated small trial only. Absolute boot-monotonic deadline,
    // shared with the independently running renderer process.
    if(deTrialSmall())s->trialDeadline=GetTickCount64()+DE_TRIAL_MS;
#ifdef COMPACT_DESKTOP_MOCK_TEST
    s->mockRoot=deId(mockRoot);
#endif
    l->job=CreateJobObjectW(NULL,NULL);if(!l->job)goto fail;
    JOBOBJECT_EXTENDED_LIMIT_INFORMATION limits={0};
    limits.BasicLimitInformation.LimitFlags=JOB_OBJECT_LIMIT_KILL_ON_JOB_CLOSE|JOB_OBJECT_LIMIT_ACTIVE_PROCESS;
    limits.BasicLimitInformation.ActiveProcessLimit=1;
    if(!SetInformationJobObject(l->job,JobObjectExtendedLimitInformation,&limits,sizeof limits)||
       !DuplicateHandle(GetCurrentProcess(),l->job,GetCurrentProcess(),&jobQuery,JOB_OBJECT_QUERY,TRUE,0))goto fail;
    WCHAR path[MAX_PATH],cmd[MAX_PATH+200];
    DWORD len=GetModuleFileNameW(NULL,path,ARRAYSIZE(path));if(!len||len>=ARRAYSIZE(path))goto fail;
    int n=swprintf(cmd,ARRAYSIZE(cmd),L"\"%ls\" --compact-desktop-renderer %llu %llu %llu %llu %llu %llu",
        path,(unsigned long long)(uintptr_t)l->mapping,(unsigned long long)(uintptr_t)l->stop,
        (unsigned long long)(uintptr_t)l->frame,(unsigned long long)(uintptr_t)parent,
        (unsigned long long)(uintptr_t)jobQuery,(unsigned long long)ticket);
    if(n<0||n>=(int)ARRAYSIZE(cmd))goto fail;
    HANDLE handles[]={l->mapping,l->stop,l->frame,parent,jobQuery};
    SIZE_T need=0;InitializeProcThreadAttributeList(NULL,1,0,&need);
    LPPROC_THREAD_ATTRIBUTE_LIST attrs=need?malloc(need):NULL;
    if(!attrs)goto fail;
    BOOL init=InitializeProcThreadAttributeList(attrs,1,0,&need);
    BOOL restricted=init&&UpdateProcThreadAttribute(attrs,0,PROC_THREAD_ATTRIBUTE_HANDLE_LIST,handles,sizeof handles,NULL,NULL);
    STARTUPINFOEXW startup={0};startup.StartupInfo.cb=sizeof startup;startup.lpAttributeList=attrs;
    startup.StartupInfo.dwFlags=STARTF_USESHOWWINDOW;startup.StartupInfo.wShowWindow=SW_HIDE;
    PROCESS_INFORMATION pi={0};
    BOOL made=restricted&&CreateProcessW(path,cmd,NULL,NULL,TRUE,
                  CREATE_SUSPENDED|EXTENDED_STARTUPINFO_PRESENT|CREATE_NO_WINDOW,NULL,NULL,&startup.StartupInfo,&pi);
    if(init)DeleteProcThreadAttributeList(attrs);free(attrs);
    if(!made)goto fail;
    l->process=pi.hProcess;
    // No code runs in the child before exact ownership is established.
    if(!AssignProcessToJobObject(l->job,pi.hProcess)||ResumeThread(pi.hThread)==(DWORD)-1){
        TerminateProcess(pi.hProcess,0xD311);CloseHandle(pi.hThread);goto fail;
    }
    CloseHandle(pi.hThread);CloseHandle(parent);CloseHandle(jobQuery);return 1;
fail:
    if(parent)CloseHandle(parent);if(jobQuery)CloseHandle(jobQuery);
    deCloseLink(l);return 0;
}
static int deLong(HWND h,int which,LONG_PTR *out){
    SetLastError(0);*out=GetWindowLongPtrW(h,which);return *out||!GetLastError();
}
static int deObjectName(HANDLE h,WCHAR *name,DWORD bytes){
    DWORD got=0;return h&&GetUserObjectInformationW(h,UOI_NAME,name,bytes,&got)&&got>sizeof(WCHAR)&&got<=bytes;
}
static int deCurrentDesktop(WCHAR name[128]){
    WCHAR station[128],inputName[128];
    if(!deObjectName(GetProcessWindowStation(),station,sizeof station)||_wcsicmp(station,L"WinSta0")||
       !deObjectName(GetThreadDesktop(GetCurrentThreadId()),name,128*sizeof(WCHAR)))return 0;
    HDESK input=OpenInputDesktop(0,FALSE,DESKTOP_READOBJECTS);
    if(!input)return 0;
    int ok=deObjectName(input,inputName,sizeof inputName)&&!wcscmp(name,inputName);
    CloseDesktop(input);return ok;
}
static int deExplorer(DWORD pid,uint64_t *stamp,int mock){
    HANDLE h=OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION|SYNCHRONIZE,FALSE,pid);
    if(!h)return 0;
    WCHAR actual[MAX_PATH];DWORD n=ARRAYSIZE(actual);
    FILETIME born,exit,kernel,user;
    int ok=WaitForSingleObject(h,0)==WAIT_TIMEOUT&&GetProcessTimes(h,&born,&exit,&kernel,&user)&&
           QueryFullProcessImageNameW(h,0,actual,&n);
    if(!mock)ok=0;
    if(ok)*stamp=(((uint64_t)born.dwHighDateTime<<32)|born.dwLowDateTime);
    CloseHandle(h);return ok;
}
static enum E1Class deClass(const WCHAR *name,int mock){
    if(!mock)return E1_UNKNOWN;
    if(!wcscmp(name,deRenderClass))return E1_RENDER;
    if(!wcscmp(name,L"CompactE1MockRoot"))return E1_PROGMAN;
    if(!wcscmp(name,L"CompactE1MockIcons"))return E1_DEFVIEW;
    if(!wcscmp(name,L"CompactE1MockList"))return E1_LISTVIEW;
    if(!wcscmp(name,L"CompactE1MockWorker"))return E1_WORKERW;
    return E1_UNKNOWN;
}
static int deNode(HWND h,unsigned z,const WCHAR *desktop,uint64_t generation,E1Node *node,int mock){
    memset(node,0,sizeof *node);if(!h)return 0;
    DWORD pid=0,session=0,cloaked=1;DWORD tid=GetWindowThreadProcessId(h,&pid);
    LONG_PTR style,ex;WCHAR cls[128],name[128];RECT r;
    if(!tid||!pid||!ProcessIdToSessionId(pid,&session)||!GetClassNameW(h,cls,ARRAYSIZE(cls))||
       !deLong(h,GWL_STYLE,&style)||!deLong(h,GWL_EXSTYLE,&ex)||!GetWindowRect(h,&r)||
       FAILED(DwmGetWindowAttribute(h,DWMWA_CLOAKED,&cloaked,sizeof cloaked))||
       !deObjectName(GetThreadDesktop(tid),name,sizeof name))return 0;
    node->id=deId(h);node->parent=deId(GetParent(h));node->identity=generation^node->id^((uint64_t)tid<<32)^pid;
    node->pid=pid;node->tid=tid;node->session=session;node->dpi=GetDpiForWindow(h);node->z=z;node->kind=deClass(cls,mock);
    node->same_desktop=!wcscmp(name,desktop);node->pmv2=AreDpiAwarenessContextsEqual(GetWindowDpiAwarenessContext(h),DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2);
    node->uncloaked=!cloaked;node->visible=!!IsWindowVisible(h);
#ifdef COMPACT_DESKTOP_MOCK_TEST
    // An intentionally hidden owned root is not visible on the physical
    // desktop. Only logical WS_VISIBLE of its fixture descendants is modeled.
    if(mock)node->visible=node->kind==E1_PROGMAN||!!(style&WS_VISIBLE);
#endif
    if(style&WS_CHILD)node->style|=E1_CHILD;
    if(style&WS_POPUP)node->style|=E1_POPUP;
    if(ex&WS_EX_LAYERED)node->style|=E1_LAYERED;
    if(ex&WS_EX_TRANSPARENT)node->style|=E1_TRANSPARENT;
    if(ex&WS_EX_NOACTIVATE)node->style|=E1_NOACTIVATE;
    if(ex&WS_EX_TOPMOST)node->style|=E1_TOPMOST;
    if(ex&WS_EX_APPWINDOW)node->style|=E1_APPWINDOW;
    if(ex&WS_EX_NOREDIRECTIONBITMAP)node->style|=E1_NOREDIRECTION;
    node->bounds=deRect(r);
    return IsWindow(h)&&GetWindowThreadProcessId(h,NULL)==tid;
}
static int deMainUnmodified(DesktopShared *s){
    HWND h=deHwnd(s->mainWindow);DWORD pid=0;RECT r;LONG_PTR style,ex;
    if(!h||!GetWindowThreadProcessId(h,&pid)||pid!=s->parentPid||GetAncestor(h,GA_ROOT)!=h||
       !GetWindowRect(h,&r)||!deLong(h,GWL_STYLE,&style)||!deLong(h,GWL_EXSTYLE,&ex))return 0;
    return e1_eq_rect(deRect(r),s->mainRect)&&((uint32_t)style&~(WS_VISIBLE|WS_MINIMIZE|WS_MAXIMIZE))==s->mainStyle&&
           (uint32_t)ex==s->mainEx;
}
static int deSnapshot(DesktopShared *shared,HWND child,E1Snapshot *s){
    memset(s,0,sizeof *s);const int mock=1;
    HWND root=deHwnd(shared->mockRoot);
    WCHAR rootName[128]={0};
    if(!root||!GetClassNameW(root,rootName,ARRAYSIZE(rootName))||
       wcscmp(rootName,L"CompactE1MockRoot"))return 0;
    WCHAR desktop[128];if(!deCurrentDesktop(desktop))return 0;
    DWORD shellPid=0,session=0;DWORD shellTid=GetWindowThreadProcessId(root,&shellPid);
    uint64_t generation=0;
#ifdef COMPACT_DESKTOP_MOCK_TEST
    if(shellPid!=shared->parentPid)return 0;
#endif
    if(!root||!shellTid||!ProcessIdToSessionId(GetCurrentProcessId(),&session)||!session||!deExplorer(shellPid,&generation,mock))return 0;
    s->process_id=GetCurrentProcessId();s->session=session;s->shell_generation=generation;s->current_desktop=1;s->explorer_identity=1;
    s->recovery_ready=!!deRead(&shared->recovery);s->main_unmodified=deMainUnmodified(shared);
    s->target=shared->target;
    if(!deNode(root,0,desktop,generation,&s->root,mock))return 0;
    RECT client;POINT a,b;
    if(!GetClientRect(root,&client))return 0;
    a=(POINT){client.left,client.top};b=(POINT){client.right,client.bottom};
    if(!ClientToScreen(root,&a)||!ClientToScreen(root,&b))return 0;
    s->root_client_screen=(E1Rect){a.x,a.y,b.x,b.y};
#ifdef COMPACT_DESKTOP_MOCK_TEST
    // Mock monitor/work are the hidden test parent's actual client bounds.
    s->monitor=s->work=s->root_client_screen;s->monitor_count=1;
#else
    if(!deMonitorArea(&s->monitor,&s->work,&s->monitor_count))return 0;
#endif
    s->monitor_dpi=GetDpiForWindow(root);
    s->dpi_match=AreDpiAwarenessContextsEqual(GetThreadDpiAwarenessContext(),DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2)&&
                 GetDpiForWindow(deHwnd(shared->mainWindow))==s->monitor_dpi;
    HWND dirs[4]={0};unsigned count=0;
    for(HWND h=GetTopWindow(root);h;h=GetWindow(h,GW_HWNDNEXT)){
        if(count==ARRAYSIZE(dirs))return 0;
        for(unsigned j=0;j<count;j++)if(h==dirs[j])return 0;
        dirs[count++]=h;
    }
    s->direct_count=count;
    if(count!=(child?3u:2u)||!deNode(dirs[0],0,desktop,generation,&s->icons,mock)||
       !deNode(dirs[count-1],count-1,desktop,generation,&s->worker,mock))return 0;
    HWND list=GetTopWindow(dirs[0]);
    if(!list||GetWindow(list,GW_HWNDNEXT)||!deNode(list,0,desktop,generation,&s->list,mock))return 0;
    if(s->icons.tid!=shellTid||s->list.tid!=shellTid||s->worker.tid!=shellTid)return 0;
    s->no_competitor=!GetTopWindow(dirs[count-1]);
    s->no_child_input=1;
    if(child){
        if(dirs[1]!=child||!deNode(child,1,desktop,generation^shared->ticket,&s->child,mock))return 0;
        s->child_ticket=shared->ticket;
        GUITHREADINFO info={sizeof info};
        s->no_child_input=GetGUIThreadInfo(GetCurrentThreadId(),&info)&&GetForegroundWindow()!=child&&
                          info.hwndActive!=child&&info.hwndFocus!=child&&info.hwndCapture!=child;
        BYTE alpha=0;COLORREF key=0;DWORD flags=0;
        if(!GetLayeredWindowAttributes(child,&key,&alpha,&flags)||key!=RGB(1,2,3)||
           flags!=(LWA_ALPHA|LWA_COLORKEY))return 0;
    }
    s->complete=1;s->stable=1;
    return 1;
}
static int deStable(DesktopShared *shared,HWND child,E1Snapshot *out){
    E1Snapshot a,b;if(!deSnapshot(shared,child,&a)||!deSnapshot(shared,child,&b))return 0;
    if(memcmp(&a,&b,sizeof a))return 0;
    *out=b;return 1;
}
static DesktopShared *deChildShared;
static int deChildFault,deChildReady,dePaintBusy;
static uint64_t dePaintTicket,deLastPresented;
#ifdef COMPACT_DESKTOP_MOCK_TEST
// Deterministic race fixture occurs between the observed READY and CAS.
static void (*deMockBeforeAcquire)(DesktopShared *,int);
#endif
static int dePaintInit(DesktopShared *s){
    size_t bytes=0;
    if(!s||s->magic!=DE_MAGIC||!s->ticket||!deBytes(s->w,s->h,&bytes)||
       InterlockedCompareExchange64(&s->presented,0,0)!=0)return 0;
    deChildShared=s;dePaintTicket=s->ticket;deLastPresented=0;dePaintBusy=0;return 1;
}
static int dePaintAllowed(DesktopShared *s){
    return deRead(&s->status)==DE_ACTIVE&&!deRead(&s->cancel)&&!deTrialExpired(s);
}
static int dePaint(HWND h,HDC target){
    (void)h;DesktopShared *s=deChildShared;
    if(!s||s->magic!=DE_MAGIC||s->ticket!=dePaintTicket||!dePaintTicket)return 0;
    if(dePaintBusy||!dePaintAllowed(s))return 1; // No nested or stopped present.
    dePaintBusy=1;
    // Prefer the newest observed READY slot, but never wait on the producer.
    // Re-read sequence under our READING claim: READY can undergo an ABA
    // transition via WRITING between the scan and CAS. Drop only OUR old slot.
    int best=-1;uint64_t seq=0;
    for(int attempt=0;attempt<3;attempt++){
        best=-1;seq=0;
        for(int i=0;i<2;i++)if(deRead(&s->slot[i].state)==DE_READY){
            uint64_t q=(uint64_t)InterlockedCompareExchange64(&s->slot[i].sequence,0,0);
            if(best<0||q>seq){best=i;seq=q;}
        }
        if(best<0){dePaintBusy=0;return 1;}
#ifdef COMPACT_DESKTOP_MOCK_TEST
        if(deMockBeforeAcquire)deMockBeforeAcquire(s,best);
#endif
        if(InterlockedCompareExchange(&s->slot[best].state,DE_READING,DE_READY)!=DE_READY){best=-1;continue;}
        seq=(uint64_t)InterlockedCompareExchange64(&s->slot[best].sequence,0,0);
        if(!seq||seq>(uint64_t)INT64_MAX||seq<deLastPresented){
            InterlockedExchange(&s->slot[best].state,DE_FREE);best=-1;continue;
        }
        if(s->ticket!=dePaintTicket||!dePaintAllowed(s)){
            InterlockedExchange(&s->slot[best].state,DE_FREE);dePaintBusy=0;
            return s->ticket==dePaintTicket;
        }
        // If a newer slot became READY while claiming, resample within the
        // fixed budget. Same-sequence repaint is allowed; backwards isn't.
        int other=1-best;
        if(deRead(&s->slot[other].state)==DE_READY&&
           (uint64_t)InterlockedCompareExchange64(&s->slot[other].sequence,0,0)>seq){
            InterlockedExchange(&s->slot[best].state,DE_READY);best=-1;continue;
        }
        break;
    }
    if(best<0){dePaintBusy=0;return 1;}
    if(s->ticket!=dePaintTicket||!dePaintAllowed(s)){
        InterlockedExchange(&s->slot[best].state,DE_FREE);dePaintBusy=0;return s->ticket==dePaintTicket;
    }
    if(!target){InterlockedExchange(&s->slot[best].state,DE_READY);dePaintBusy=0;return 0;}
    BITMAPINFO bi={0};bi.bmiHeader=(BITMAPINFOHEADER){sizeof(BITMAPINFOHEADER),(LONG)s->w,-(LONG)s->h,1,32,BI_RGB};
    int lines=StretchDIBits(target,0,0,s->w,s->h,0,0,s->w,s->h,dePixels(s,best),&bi,DIB_RGB_COLORS,SRCCOPY);
    int flushed=GdiFlush();
#ifdef COMPACT_DESKTOP_MOCK_TEST
    // Read only the owned mock raster, never pixels in physical desktop.
    // GetPixel on a hidden DC may be unavailable; an actual owned DIB tests
    // the same GDI blit independently of visibility/compositor behavior.
    HDC proof=CreateCompatibleDC(NULL);uint32_t *proofBits=NULL;
    HBITMAP bmp=proof?CreateDIBSection(proof,&bi,DIB_RGB_COLORS,(void**)&proofBits,NULL,0):NULL;
    if(lines>0&&flushed&&bmp&&proofBits){
        SelectObject(proof,bmp);
        if(StretchDIBits(proof,0,0,s->w,s->h,0,0,s->w,s->h,dePixels(s,best),&bi,DIB_RGB_COLORS,SRCCOPY)>0){
            GdiFlush();InterlockedExchange(&s->mockFirstPixel,(LONG)(proofBits[0]&0xffffff));
            InterlockedExchange(&s->mockLastPixel,(LONG)(proofBits[(size_t)s->w*s->h-1]&0xffffff));
        }
    }
    if(proof)DeleteDC(proof);if(bmp)DeleteObject(bmp);
#endif
    InterlockedExchange(&s->slot[best].state,DE_READY);
    if(lines<=0||!flushed){dePaintBusy=0;return 0;}
    deLastPresented=seq;
    InterlockedExchange64(&s->presented,(LONG64)seq);InterlockedIncrement(&s->frames);
    dePaintBusy=0;return 1;
}
static LRESULT CALLBACK deChildProc(HWND h,UINT msg,WPARAM wp,LPARAM lp){
    switch(msg){
    case WM_NCHITTEST:return HTTRANSPARENT;
    case WM_MOUSEACTIVATE:return MA_NOACTIVATE;
    case WM_ERASEBKGND:return 1;
    case WM_PAINT:{
        PAINTSTRUCT ps;HDC dc=BeginPaint(h,&ps);
        if(dc&&deChildReady&&!dePaint(h,dc))deChildFault=1;
        EndPaint(h,&ps);return 0;
    }
    case WM_SHOWWINDOW:if(deChildReady&&!wp)deChildFault=1;break;
    case WM_ACTIVATE:if(LOWORD(wp)!=WA_INACTIVE)deChildFault=1;break;
    case WM_SETFOCUS:case WM_LBUTTONDOWN:case WM_RBUTTONDOWN:case WM_MBUTTONDOWN:
    case WM_XBUTTONDOWN:case WM_KEYDOWN:case WM_MOUSEWHEEL:deChildFault=1;return 0;
    case WM_DISPLAYCHANGE:case WM_DPICHANGED:case WM_CLOSE:deChildFault=1;return 0;
    case WM_DESTROY:if(deChildReady)deChildFault=1;return 0;
    }
    return DefWindowProcW(h,msg,wp,lp);
}
static int deLayer(HWND child,int alpha){
    BYTE got=0;COLORREF key=0;DWORD flags=0;
    return alpha>=0&&alpha<=255&&SetLayeredWindowAttributes(child,RGB(1,2,3),(BYTE)alpha,LWA_ALPHA|LWA_COLORKEY)&&
           GetLayeredWindowAttributes(child,&key,&got,&flags)&&got==alpha&&key==RGB(1,2,3)&&flags==(LWA_ALPHA|LWA_COLORKEY);
}
static int deChildStopped(DesktopShared *s,HANDLE stop,HANDLE parent){
    return deTrialExpired(s)||deRead(&s->cancel)||WaitForSingleObject(stop,0)!=WAIT_TIMEOUT||WaitForSingleObject(parent,0)!=WAIT_TIMEOUT;
}
static int deChildMain(DesktopShared *s,HANDLE stop,HANDLE frame,HANDLE parent){
    if(!dePaintInit(s))return 1;
    deChildFault=deChildReady=0;E1State state=e1_init();E1Snapshot snapshot;HWND child=NULL;
    E1Reason reason=E1_ADAPTER_ERROR;int established=0;
    if(!AreDpiAwarenessContextsEqual(GetThreadDpiAwarenessContext(),DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2))
        SetThreadDpiAwarenessContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2);
    InterlockedExchange(&s->stage,1); // inspect host
    E1Result result=e1_step(&state,(E1Event){.kind=E1_ENTER,.now_ms=GetTickCount64()});
    // The IPC ticket is separate from the policy's local single request.
    if(!(result.actions&E1_QUERY_HOST)||deChildStopped(s,stop,parent)||!deStable(s,NULL,&snapshot))goto done;
    result=e1_step(&state,(E1Event){.kind=E1_HOST_RESULT,.ticket=state.ticket,.now_ms=GetTickCount64(),.snapshot=&snapshot,.ok=true});
    if(!(result.actions&E1_CREATE_HIDDEN)){reason=result.reason;goto done;}
    InterlockedExchange(&s->stage,2); // immediate pre-create recheck
    E1Snapshot again;
    if(!deStable(s,NULL,&again)||e1_host(&again,false)!=E1_OK||!e1_same_host(&state.anchor,&again)||deChildStopped(s,stop,parent))goto done;
    WNDCLASSW wc={.lpfnWndProc=deChildProc,.hInstance=GetModuleHandleW(NULL),.lpszClassName=deRenderClass};
    if(!RegisterClassW(&wc)&&GetLastError()!=ERROR_CLASS_ALREADY_EXISTS)goto done;
    HWND root=deHwnd(again.root.id);POINT l={s->target.l,s->target.t},r={s->target.r,s->target.b};
    if(!ScreenToClient(root,&l)||!ScreenToClient(root,&r)||r.x-l.x!=(int)s->w||r.y-l.y!=(int)s->h)goto done;
    InterlockedExchange(&s->stage,3); // owned hidden HWND
    child=CreateWindowExW(WS_EX_LAYERED|WS_EX_TRANSPARENT|WS_EX_NOACTIVATE|WS_EX_NOPARENTNOTIFY,
                          wc.lpszClassName,L"",WS_CHILD,l.x,l.y,s->w,s->h,root,NULL,wc.hInstance,NULL);
    if(!child)goto done;
    InterlockedExchange64((volatile LONG64*)&s->childWindow,(LONG64)deId(child));
    InterlockedExchange(&s->stage,4); // own ordering and layer attributes
    int alpha=deRead(&s->opacity);
    if(!SetWindowPos(child,deHwnd(again.icons.id),l.x,l.y,s->w,s->h,SWP_NOACTIVATE)||
       !deLayer(child,alpha))goto done;
    HDC dc=GetDC(child);if(!dc)goto done;
    SetDCBrushColor(dc,RGB(1,2,3));RECT client={0,0,(LONG)s->w,(LONG)s->h};
    BOOL painted=FillRect(dc,&client,GetStockObject(DC_BRUSH));GdiFlush();ReleaseDC(child,dc);if(!painted)goto done;
    InterlockedExchange(&s->stage,5); // verify hidden
    result=e1_step(&state,(E1Event){.kind=E1_CREATED,.ticket=state.ticket,.now_ms=GetTickCount64(),.ok=true});
    if(!(result.actions&E1_QUERY_HIDDEN)||deChildStopped(s,stop,parent)||!deStable(s,child,&snapshot))goto done;
    // Adapter identity ticket is checked against the inherited IPC ticket;
    // the pure controller uses its own monotonically scoped request number.
    if(snapshot.child_ticket!=s->ticket)goto done;
    snapshot.child_ticket=state.ticket;
    result=e1_step(&state,(E1Event){.kind=E1_HIDDEN_RESULT,.ticket=state.ticket,.now_ms=GetTickCount64(),.snapshot=&snapshot,.ok=true});
    if(!(result.actions&E1_SHOW_OWN)){reason=result.reason;goto done;}
    if(!deStable(s,child,&snapshot)||deChildStopped(s,stop,parent)||snapshot.child_ticket!=s->ticket)goto done;
    snapshot.child_ticket=state.ticket;
    if(e1_child(&state.anchor,&snapshot,state.ticket,false)!=E1_OK)goto done;
    InterlockedExchange(&s->stage,6); // show and verify own child
    deChildReady=1;ShowWindow(child,SW_SHOWNOACTIVATE);
    if(!deStable(s,child,&snapshot)||deChildFault||snapshot.child_ticket!=s->ticket)goto done;
    snapshot.child_ticket=state.ticket;
    result=e1_step(&state,(E1Event){.kind=E1_SHOWN_RESULT,.ticket=state.ticket,.now_ms=GetTickCount64(),.snapshot=&snapshot,.ok=true});
    if(!(result.actions&E1_REPORT_ACTIVE)){reason=result.reason;goto done;}
    InterlockedExchange(&s->stage,7); // bounded live/watch lifecycle
    established=1;dePulse(s);InterlockedExchange(&s->status,DE_ACTIVE);
    ULONGLONG watch=GetTickCount64()+250;HANDLE events[]={stop,parent,frame};
    while(!deChildStopped(s,stop,parent)){
#ifdef COMPACT_DESKTOP_MOCK_TEST
        if(deRead(&s->mockStall)){Sleep(5000);continue;}
#endif
        DWORD wait=MsgWaitForMultipleObjects(ARRAYSIZE(events),events,FALSE,25,QS_ALLINPUT);
        if(wait==WAIT_OBJECT_0||wait==WAIT_OBJECT_0+1){reason=E1_USER_UNLOCK;break;}
        if(wait==WAIT_FAILED||deChildFault){reason=E1_BAD_INPUT;break;}
        MSG msg;
        for(unsigned i=0;i<32&&PeekMessageW(&msg,NULL,0,0,PM_REMOVE);i++){
            if(msg.message==WM_QUIT){deChildFault=1;break;}
            TranslateMessage(&msg);DispatchMessageW(&msg);
        }
        int newAlpha=deRead(&s->opacity);
        if(newAlpha!=alpha){
            if(!deLayer(child,newAlpha))break;
            alpha=newAlpha;
        }
        if(wait==WAIT_OBJECT_0+2&&!deChildFault&&!deChildStopped(s,stop,parent)){
            HDC target=GetDC(child);
            if(!target)break;
            int ok=dePaint(child,target);ReleaseDC(child,target);if(!ok)break;
        }
        if(GetTickCount64()>=watch){
            if(deChildFault||!deStable(s,child,&snapshot)||snapshot.child_ticket!=s->ticket){reason=E1_HOST_CHANGED;break;}
            snapshot.child_ticket=state.ticket;
            result=e1_step(&state,(E1Event){.kind=E1_WATCH_RESULT,.ticket=state.ticket,.now_ms=GetTickCount64(),.snapshot=&snapshot,.ok=true});
            if(state.phase!=E1_BEHIND){reason=result.reason;break;}
            dePulse(s);watch=GetTickCount64()+250;
        }
    }
    if(deChildStopped(s,stop,parent))reason=E1_USER_UNLOCK;
done:
    InterlockedExchange(&s->status,DE_STOPPING);
    deChildReady=0;
    if(child&&IsWindow(child)){
        DWORD pid;GetWindowThreadProcessId(child,&pid);
        if(pid==GetCurrentProcessId()){
            ShowWindow(child,SW_HIDE);
            if(!DestroyWindow(child))reason=E1_RESTORE_UNPROVEN;
        }
    }
    if(child&&IsWindow(child))reason=E1_RESTORE_UNPROVEN;
    InterlockedExchange(&s->reason,reason);
    InterlockedExchange(&s->status,established&&reason==E1_USER_UNLOCK?DE_DONE:DE_FAILED);
    return reason==E1_USER_UNLOCK?0:1;
}
static int deUnsigned(const WCHAR *str,uint64_t *out){
    if(!str||!*str)return 0;
    uint64_t n=0;
    for(;*str;str++){if(*str<L'0'||*str>L'9'||n>(UINT64_MAX-(unsigned)(*str-L'0'))/10)return 0;n=n*10+(unsigned)(*str-L'0');}
    *out=n;return n!=0;
}
static int deArgHandle(const WCHAR *str,HANDLE *out){
    uint64_t raw=0;if(!deUnsigned(str,&raw)||raw>(uint64_t)UINTPTR_MAX)return 0;
    *out=(HANDLE)(uintptr_t)raw;DWORD flags=0;return GetHandleInformation(*out,&flags);
}
static int deParentClass(HWND h){
    WCHAR cls[128]={0};
    int len=GetClassNameW(h,cls,ARRAYSIZE(cls));
    if(len<=0||len>=(int)ARRAYSIZE(cls)-1||cls[len]!=0)return 0;
#ifndef COMPACT_DESKTOP_MOCK_TEST
    return !wcscmp(cls,L"CompactFFT");
#else
    return !_wcsicmp(cls,L"Static");
#endif
}
// This is an internal same-executable mode, checked before ordinary instance
// lookup, profile, tray, capture or UI initialization. Invalid requests exit.
static int deRendererMode(void){
    int argc=0;LPWSTR *argv=CommandLineToArgvW(GetCommandLineW(),&argc);
    if(!argv)return 0;
    int requested=argc>1&&!wcscmp(argv[1],L"--compact-desktop-renderer");
    if(!requested){LocalFree(argv);return 0;}
    if(argc!=8){LocalFree(argv);return 1;}
    HANDLE map=NULL,stop=NULL,frame=NULL,parent=NULL,job=NULL;
    uint64_t ticket=0;
    int ok=deUnsigned(argv[7],&ticket)&&deArgHandle(argv[2],&map)&&deArgHandle(argv[3],&stop)&&deArgHandle(argv[4],&frame)&&deArgHandle(argv[5],&parent)&&deArgHandle(argv[6],&job);
    LocalFree(argv);if(!ok)return 1;
    DesktopShared *s=MapViewOfFile(map,FILE_MAP_ALL_ACCESS,0,0,sizeof(DesktopShared));
    size_t bytes=0;DWORD parentPid=GetProcessId(parent);
    if(!s||s->magic!=DE_MAGIC||s->ticket!=ticket||!parentPid||parentPid!=s->parentPid||
       !deBytes(s->w,s->h,&bytes)){if(s)UnmapViewOfFile(s);return 1;}
    UnmapViewOfFile(s);s=MapViewOfFile(map,FILE_MAP_ALL_ACCESS,0,0,bytes);
    if(!s)return 1;
    // Reject borrowed handles to processes/objects not belonging to the
    // parent/control session; require membership in an inherited own job.
    BOOL inJob=FALSE;WCHAR parentPath[MAX_PATH],selfPath[MAX_PATH];DWORD pn=ARRAYSIZE(parentPath);
    DWORD selfLen=GetModuleFileNameW(NULL,selfPath,ARRAYSIZE(selfPath));
    JOBOBJECT_EXTENDED_LIMIT_INFORMATION limits={0};
    if(!IsProcessInJob(GetCurrentProcess(),job,&inJob)||!inJob||
       !QueryInformationJobObject(job,JobObjectExtendedLimitInformation,&limits,sizeof limits,NULL)||
       !(limits.BasicLimitInformation.LimitFlags&JOB_OBJECT_LIMIT_KILL_ON_JOB_CLOSE)||
       !(limits.BasicLimitInformation.LimitFlags&JOB_OBJECT_LIMIT_ACTIVE_PROCESS)||limits.BasicLimitInformation.ActiveProcessLimit!=1||
       !selfLen||selfLen>=ARRAYSIZE(selfPath)||!QueryFullProcessImageNameW(parent,0,parentPath,&pn)||_wcsicmp(parentPath,selfPath)||
       !deMainUnmodified(s))ok=0;
    if(ok&&!deParentClass(deHwnd(s->mainWindow)))ok=0;
    // The child independently checks the same opt-in flag and deadline;
    // forged/expired or normal-mode deadlines fail closed before creation.
    ULONGLONG now=GetTickCount64();
    if(deTrialSmall()){
        if(!s->trialDeadline||s->trialDeadline<=now||s->trialDeadline-now>DE_TRIAL_MS)ok=0;
    }else if(s->trialDeadline)ok=0;
    CloseHandle(job);
    if(ok)deChildMain(s,stop,frame,parent);
    UnmapViewOfFile(s);CloseHandle(map);CloseHandle(stop);CloseHandle(frame);CloseHandle(parent);
    return 1;
}

#else
static int deRendererMode(void){
    int argc=0;LPWSTR *argv=CommandLineToArgvW(GetCommandLineW(),&argc);
    if(!argv)return 1;
    int requested=argc>1&&!wcscmp(argv[1],L"--compact-desktop-renderer");
    LocalFree(argv);
    // Never parse handle arguments or initialize a renderer in this build.
    return requested;
}
#endif // COMPACT_DESKTOP_MOCK_TEST
