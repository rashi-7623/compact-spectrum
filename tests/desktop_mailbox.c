/* Owned memory/DIB-only regression. No Explorer, audio, tray or screen reads. */
#define COMPACT_UI_TEST
#define COMPACT_DESKTOP_MOCK_TEST
#include "../windows.c"
static int checks,bad;
static HDC target;
static uint32_t *mailboxBits;
static void ck(const char *s,int ok){printf("%s %s\n",ok?"PASS":"FAIL",s);checks++;bad+=!ok;}
static uint64_t shown(DesktopShared *s){return (uint64_t)InterlockedCompareExchange64(&s->presented,0,0);}
static uint32_t pixel(void){GdiFlush();return mailboxBits[0]&0xffffff;}
static void seedSlot(DesktopShared *s,int i,uint64_t seq,uint32_t color,LONG state){
    InterlockedExchange(&s->slot[i].state,DE_WRITING);
    for(unsigned j=0;j<s->w*s->h;j++)dePixels(s,i)[j]=color;
    InterlockedExchange64(&s->slot[i].sequence,(LONG64)seq);
    InterlockedExchange(&s->slot[i].state,state);
}
static DesktopShared *newShared(uint64_t ticket){
    size_t bytes;if(!deBytes(100,70,&bytes))return NULL;
    DesktopShared *s=calloc(1,bytes);if(!s)return NULL;
    s->magic=DE_MAGIC;s->ticket=ticket;s->w=100;s->h=70;s->status=DE_ACTIVE;return s;
}
static void aba(DesktopShared *s,int chosen){
    deMockBeforeAcquire=NULL;seedSlot(s,chosen,11,0x1122aa,DE_READY);
}
static void newer(DesktopShared *s,int chosen){
    deMockBeforeAcquire=NULL;seedSlot(s,1-chosen,18,0x18ee20,DE_READY);
}
static int reentered;
static void reenter(DesktopShared *s,int chosen){
    (void)chosen;deMockBeforeAcquire=NULL;
    uint64_t seq=shown(s);LONG states[]={deRead(&s->slot[0].state),deRead(&s->slot[1].state)};
    reentered=dePaint(NULL,target)&&shown(s)==seq&&states[0]==deRead(&s->slot[0].state)&&states[1]==deRead(&s->slot[1].state);
}
static void cancelAfterScan(DesktopShared *s,int chosen){
    (void)chosen;deMockBeforeAcquire=NULL;InterlockedExchange(&s->cancel,1);
}
static uint32_t sequenceColor(uint64_t n){return 0x123400u|((uint32_t)n&255u);}
typedef struct {DesktopLink link;volatile LONG done;int sent;} Producer;
static DWORD WINAPI produce(void *raw){
    Producer *p=raw;uint32_t data[7000];
    for(int k=0;k<450;k++){
        uint32_t color=sequenceColor(p->link.seq+1);
        for(int i=0;i<7000;i++)data[i]=color;
        p->sent+=dePublish(&p->link,data,100,70);
        Sleep(1);
    }
    InterlockedExchange(&p->done,1);return 0;
}
int main(void){
    DesktopShared *s=newShared(41);if(!s)return 3;
    BITMAPINFO bi={0};bi.bmiHeader=(BITMAPINFOHEADER){sizeof(BITMAPINFOHEADER),100,-70,1,32,BI_RGB};
    target=CreateCompatibleDC(NULL);HBITMAP bmp=CreateDIBSection(target,&bi,DIB_RGB_COLORS,(void**)&mailboxBits,NULL,0);
    if(!target||!bmp||!mailboxBits)return 3;
    HGDIOBJ previous=SelectObject(target,bmp);
    s->magic=UINT64_C(0x43534445534b3031);
    ck("Older IPC layout magic rejected before painting",!dePaintInit(s));
    s->magic=DE_MAGIC;
    ck("Valid ticket initializes watermark at zero",dePaintInit(s)&&!deLastPresented);
    seedSlot(s,0,10,0xdd0033,DE_READY);seedSlot(s,1,9,0x005588,DE_READY);
    ck("Newest READY presents seq10 and exact pixels",dePaint(NULL,target)&&shown(s)==10&&pixel()==0xdd0033);
    InterlockedExchange(&s->slot[0].state,DE_WRITING);
    LONG frames=deRead(&s->frames);
    ck("Previous seq9 rejected while latest WRITING, only own stale slot freed",
       dePaint(NULL,target)&&shown(s)==10&&pixel()==0xdd0033&&deRead(&s->frames)==frames&&
       deRead(&s->slot[0].state)==DE_WRITING&&deRead(&s->slot[1].state)==DE_FREE);
    InterlockedExchange(&s->slot[1].state,DE_READING);
    ck("Busy WRITING/READING hold previous frame without releasing either",
       dePaint(NULL,target)&&shown(s)==10&&pixel()==0xdd0033&&s->slot[0].state==DE_WRITING&&s->slot[1].state==DE_READING);
    seedSlot(s,1,11,0x00ee55,DE_READY);
    ck("New seq11 presents and same-sequence redraw remains valid",dePaint(NULL,target)&&shown(s)==11&&pixel()==0x00ee55&&
       dePaint(NULL,target)&&shown(s)==11&&pixel()==0x00ee55);
    seedSlot(s,0,12,0x120000,DE_READY);seedSlot(s,1,13,0x130000,DE_READY);
    ck("Reverse slot order selects latest seq13",dePaint(NULL,target)&&shown(s)==13&&pixel()==0x130000);
    seedSlot(s,0,15,0x150000,DE_READY);seedSlot(s,1,14,0x140000,DE_READY);deMockBeforeAcquire=aba;
    ck("Recheck after ABA CAS rejects substituted older seq and presents seq14",dePaint(NULL,target)&&shown(s)==14&&
       pixel()==0x140000&&s->slot[0].state==DE_FREE);
    seedSlot(s,0,17,0x170000,DE_READY);seedSlot(s,1,16,0x160000,DE_READY);deMockBeforeAcquire=newer;
    ck("Newer READY appears during acquisition; latest seq18 wins",dePaint(NULL,target)&&shown(s)==18&&pixel()==0x18ee20);
    seedSlot(s,0,19,0x190000,DE_READY);deMockBeforeAcquire=reenter;
    ck("Nested paint cannot touch outer acquisition",dePaint(NULL,target)&&reentered&&shown(s)==19&&pixel()==0x190000);
    seedSlot(s,1,20,0x200000,DE_READY);
    uint64_t seq=shown(s);uint32_t old=pixel();frames=s->frames;s->ticket=42;
    ck("Stale ticket rejects before claiming any slot",!dePaint(NULL,target)&&shown(s)==seq&&pixel()==old&&
       s->slot[1].state==DE_READY&&s->frames==frames);
    s->ticket=41;seedSlot(s,0,21,0x210000,DE_READING);
    InterlockedExchange(&s->cancel,1);
    ck("Already canceled session maintains previous frame and foreign claim",dePaint(NULL,target)&&
       shown(s)==seq&&pixel()==old&&s->slot[0].state==DE_READING&&s->slot[1].state==DE_READY);
    s->cancel=0;deMockBeforeAcquire=cancelAfterScan;
    ck("Cancel after scan frees only our acquired slot, no draw",dePaint(NULL,target)&&shown(s)==seq&&pixel()==old&&
       s->slot[0].state==DE_READING&&s->slot[1].state==DE_FREE);
    s->cancel=0;s->status=DE_STOPPING;seedSlot(s,1,22,0x220000,DE_READY);
    ck("STOPPING blocks redraw",dePaint(NULL,target)&&shown(s)==seq&&pixel()==old&&s->slot[1].state==DE_READY);
    s->status=DE_ACTIVE;
    ck("Actual failed GDI draw does not increment watermark/frames",!dePaint(NULL,(HDC)(uintptr_t)1)&&
       shown(s)==seq&&pixel()==old&&s->frames==frames&&s->slot[1].state==DE_READY);
    ck("Successful retry advances exactly once",dePaint(NULL,target)&&shown(s)==22&&pixel()==0x220000&&s->frames==frames+1);
    s->trialDeadline=GetTickCount64()-1;seedSlot(s,1,23,0x230000,DE_READY);
    ck("Expired trial never presents further raster",dePaint(NULL,target)&&shown(s)==22&&pixel()==0x220000);
    s->trialDeadline=0;seedSlot(s,0,0,0xff0000,DE_READY);seedSlot(s,1,UINT64_MAX,0xff00ff,DE_READY);
    ck("Reserved zero and wrapped sequence discarded, no frame rollback",dePaint(NULL,target)&&shown(s)==22&&
       pixel()==0x220000&&s->slot[0].state==DE_FREE&&s->slot[1].state==DE_FREE);
    DesktopLink end={.s=s,.seq=INT64_MAX,.stop=CreateEventW(NULL,TRUE,FALSE,NULL),.frame=CreateEventW(NULL,FALSE,FALSE,NULL)};
    uint32_t data[7000]={0};
    ck("Exhausted sequence stops ticket without wrapping or modifying slots",!dePublish(&end,data,100,70)&&s->cancel&&
       WaitForSingleObject(end.stop,0)==WAIT_OBJECT_0&&s->slot[0].state==DE_FREE&&s->slot[1].state==DE_FREE);
    CloseHandle(end.stop);CloseHandle(end.frame);
    DesktopShared *fresh=newShared(42);ck("Fresh ticket resets only fresh watermark",dePaintInit(fresh)&&!shown(fresh)&&!deLastPresented);
    seedSlot(fresh,0,1,0x000123,DE_READY);
    ck("New ticket accepts sequence1 after previous ticket22",dePaint(NULL,target)&&shown(fresh)==1&&pixel()==0x000123);
    ck("Already-published ticket cannot reset child watermark",!dePaintInit(fresh)&&deLastPresented==1);
    HWND mock=CreateWindowExW(WS_EX_TOOLWINDOW,L"STATIC",L"",WS_POPUP,0,0,100,100,NULL,NULL,NULL,NULL);
    ck("Explicit valid class on hidden owned normal-control fixture",mock&&deParentClass(mock));
    ck("Invalid class HWND safely rejected",!deParentClass(NULL));
    DestroyWindow(mock);ck("Destroyed own HWND class query fails closed",!deParentClass(mock));
    WCHAR name[128];for(int i=0;i<127;i++)name[i]=L'Q';name[127]=0;
    WNDCLASSW wc={.lpfnWndProc=DefWindowProcW,.hInstance=GetModuleHandleW(NULL),.lpszClassName=name};
    RegisterClassW(&wc);HWND longClass=CreateWindowExW(WS_EX_TOOLWINDOW,name,L"",WS_POPUP,0,0,100,100,NULL,NULL,wc.hInstance,NULL);
    ck("Truncated/long or wrong class cannot authorize renderer",longClass&&!deParentClass(longClass));if(longClass)DestroyWindow(longClass);
    DesktopShared *concurrent=newShared(43);ck("Concurrent fixture new ticket",dePaintInit(concurrent));
    Producer prod={.link={.s=concurrent,.stop=CreateEventW(NULL,TRUE,FALSE,NULL),.frame=CreateEventW(NULL,FALSE,FALSE,NULL)}};
    HANDLE thread=CreateThread(NULL,0,produce,&prod,0,NULL);
    uint64_t last=0;int stable=1,advances=0;ULONGLONG deadline=GetTickCount64()+11000;
    while(thread&&GetTickCount64()<deadline){
        stable&=dePaint(NULL,target);uint64_t z=shown(concurrent);
        if(z<last)stable=0;
        if(z>last){advances++;stable&=pixel()==sequenceColor(z);last=z;}
        if(deRead(&prod.done)&&z==prod.link.seq)break;
        Sleep(1);
    }
    int done=thread&&WaitForSingleObject(thread,2000)==WAIT_OBJECT_0;
    ck("Concurrent real producer/consumer monotonic exact pixels, latest survives",done&&stable&&advances>=30&&last==prod.link.seq);
    printf("  producer=%d published=%llu presented=%llu observed_advances=%d missed=%ld\n",prod.sent,(unsigned long long)prod.link.seq,
           (unsigned long long)last,advances,(long)concurrent->missed);
    if(thread)CloseHandle(thread);if(!done)return 1;CloseHandle(prod.link.stop);CloseHandle(prod.link.frame);
    SelectObject(target,previous);DeleteDC(target);DeleteObject(bmp);deChildShared=NULL;free(s);free(fresh);free(concurrent);
    printf("%d mailbox native checks, %d failures\n",checks,bad);return bad!=0;
}
