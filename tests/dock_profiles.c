// Opt-in hidden DTR2 storage test. Run write/read in a fresh directory with
// LOCALAPPDATA=<cwd>\dock-localappdata. No ordinary profile access.
#define _WIN32_WINNT 0x0A00
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <stdint.h>
#include <stdio.h>
static volatile LONG failTree,failGradient,failMove,failFlush;
static BOOL WINAPI testWrite(LPCWSTR s,LPCWSTR k,LPVOID p,UINT n,LPCWSTR f){
    if((!wcscmp(k,L"tree2")||!wcscmp(s,L"PresetTrees2"))&&InterlockedExchange(&failTree,0))return FALSE;
    if((!wcscmp(k,L"gradient1")||!wcscmp(s,L"PresetGradients1"))&&InterlockedExchange(&failGradient,0))return FALSE;
    return WritePrivateProfileStructW(s,k,p,n,f);
}
static BOOL WINAPI testMove(LPCWSTR a,LPCWSTR b,DWORD f){
    if(InterlockedExchange(&failMove,0)){SetLastError(ERROR_SHARING_VIOLATION);return FALSE;}
    return MoveFileExW(a,b,f);
}
static BOOL WINAPI testFlush(HANDLE h){
    if(InterlockedExchange(&failFlush,0))return FALSE;
    return FlushFileBuffers(h);
}
static int WINAPI testDialog(HWND h,LPCWSTR a,LPCWSTR b,UINT kind){
    (void)h;(void)a;(void)b;(void)kind;return IDYES;
}
#define WritePrivateProfileStructW testWrite
#define MoveFileExW testMove
#define FlushFileBuffers testFlush
#define MessageBoxW testDialog
#define COMPACT_UI_TEST
#include "../windows.c"
#undef WritePrivateProfileStructW
#undef MoveFileExW
#undef FlushFileBuffers
#undef MessageBoxW
_Static_assert(sizeof(Workspace)==216&&sizeof(Arrangement)==72&&DT_WIRE_BYTES==128&&CSG_WIRE_BYTES==1092,
               "legacy record sizes");
static int checks,bad;
static void ck(const char *s,int ok){printf("%s %s\n",ok?"PASS":"FAIL",s);checks++;bad+=!ok;}
static uint64_t hashFile(void){
    BYTE b[4096];DWORD got;uint64_t h=1469598103934665603ULL;
    HANDLE f=CreateFileW(ini,GENERIC_READ,FILE_SHARE_READ|FILE_SHARE_WRITE|FILE_SHARE_DELETE,NULL,OPEN_EXISTING,0,NULL);
    if(f==INVALID_HANDLE_VALUE)return 0;
    BOOL ok;while((ok=ReadFile(f,b,sizeof b,&got,NULL))&&got)for(DWORD i=0;i<got;i++){h^=b[i];h*=1099511628211ULL;}
    CloseHandle(f);return ok?h:0;
}
static int init(void){
    WCHAR cwd[MAX_PATH],dir[MAX_PATH];
    if(!GetCurrentDirectoryW(MAX_PATH,cwd)||!GetEnvironmentVariableW(L"LOCALAPPDATA",dir,MAX_PATH))return 0;
    size_t n=wcslen(cwd);
    if(_wcsnicmp(cwd,dir,n)||dir[n]!=L'\\'||wcscmp(dir+n+1,L"dock-localappdata"))return 0;
    loadSettings();
    if(!wcsstr(ini,L"\\dock-localappdata\\CompactSpectrum\\settings.ini"))return 0;
    QueryPerformanceFrequency(&frequency);fonts();
    window=CreateWindowW(L"STATIC",L"Hidden DTR2 profile",WS_POPUP,0,0,1000,300,NULL,NULL,NULL,NULL);
    panel=CreateWindowW(L"STATIC",L"Hidden DTR2 profile",WS_POPUP,0,0,500,610,NULL,NULL,NULL,NULL);
    return window&&panel&&!IsWindowVisible(window)&&!IsWindowVisible(panel)&&!capture;
}
static void save(void){changed();saveSettings();finishSave(1);}
static int treeWire(LPCWSTR s,LPCWSTR k,const DTVState *want){
    DTVState got;return readDockRecord(ini,s,k,&got)==1&&dtv_equal(&got,want);
}
static int gradWire(LPCWSTR s,LPCWSTR k){
    CsgBank b;uint8_t a[CSG_WIRE_BYTES],v[CSG_WIRE_BYTES];
    CsgBank expected;gradientSnapshot(&expected,&opt,&style,&work,0x1ff);
    return readGradientRecord(ini,s,k,&b)==1&&csg_encode(&b,a,sizeof a)&&csg_encode(&expected,v,sizeof v)&&!memcmp(a,v,sizeof a);
}
static int foreign(void){
    WCHAR b[20];GetPrivateProfileStringW(L"Foreign",L"keep",L"",b,20,ini);
    return !wcscmp(b,L"unchanged");
}
static void fixture(int i){
    opt=defaults;opt.width=1000;opt.height=300;opt.zoom=100;
    work=INITIAL_WORKSPACE;style=automatic;options=standard;
    layout=(Arrangement){.shape=ACROSS,.horizontal={430+i*10}};
    mode=SPECTRUM;opt.meters=0;options.extra[0]=WAVEFORM+1;
    dropLegacyDock();dockOpaque=dockPersist=0;
    fonts();SetWindowPos(window,NULL,0,0,1000,300,SWP_NOZORDER|SWP_NOMOVE|SWP_NOACTIVATE);
    arrange(1000,300);
    flipMeter((i%6)+2);arrange(1000,300);
    DTVPlan p;int source=meterList[meterCount-1];
    if(dtv_preview_drop(&dockTree,(DTDrop){source,SPECTRUM,DT_ZONE_BOTTOM,-1,350000},dockArea(),dockScale(),&p)==DT_OK)
        dockAccept(&p,source);
    flipMeter(WAVEFORM);arrange(1000,300); // Save a known but inactive leaf.
    gradientClearAll();
    CsgGradient g={.kind=CSG_RGB_POS,.count=4,.stop={{0,RGB(5,10,20)},{250,RGB(70+i,80,90)},
          {700,RGB(140,150,160)},{1000,RGB(210,220,230)}}};
    work.paint[WAVEFORM]=(Paint){CUSTOM,1,{csg_sample_unchecked(&g,0,vivid),
                                        csg_sample_unchecked(&g,.5,vivid),csg_sample_unchecked(&g,1,vivid)}};
    gradientStoreStops(WAVEFORM,&g,0);
}
typedef struct {uint8_t tree[DT_WIRE_BYTES],grad[CSG_WIRE_BYTES];} Sample;
static Sample expected[13];
static void snapshot(Sample *s){
    CsgBank g;dtv_encode(&dockTree,s->tree);
    gradientSnapshot(&g,&opt,&style,&work,0x1ff);csg_encode(&g,s->grad,sizeof s->grad);
}
static int allSlots(int n){
    uint8_t t[DT_WIRE_BYTES],g[CSG_WIRE_BYTES];
    for(int i=0;i<n;i++)
        if(!GetPrivateProfileStructW(L"PresetTrees2",slots[i],t,sizeof t,ini)||
           !GetPrivateProfileStructW(L"PresetGradients1",slots[i],g,sizeof g,ini)||
           memcmp(t,expected[i].tree,sizeof t)||memcmp(g,expected[i].grad,sizeof g))return 0;
    return 1;
}
static void writePhase(void){
    ck("Fresh local fixture",GetFileAttributesW(ini)==INVALID_FILE_ATTRIBUTES);
    fixture(0);save();
    ck("Atomic new DTR2 + CSG1",!dirty&&!saveFailed&&treeWire(L"Compact",L"tree2",&dockTree)&&
       gradWire(L"Compact",L"gradient1"));
    ck("Seed foreign key",WritePrivateProfileStringW(L"Foreign",L"keep",L"unchanged",ini));
    uint64_t before=hashFile();fixture(1);
    failTree=1;save();ck("DTR2 partial failure preserves prior INI",dirty&&saveFailed&&hashFile()==before);
    failGradient=1;save();ck("CSG1 partial failure preserves prior INI",dirty&&saveFailed&&hashFile()==before);
    failFlush=1;save();ck("Flush failure preserves prior INI",dirty&&saveFailed&&hashFile()==before);
    failMove=1;save();ck("Replace failure preserves prior INI",dirty&&saveFailed&&hashFile()==before);
    HANDLE lock=CreateFileW(ini,GENERIC_READ,FILE_SHARE_READ,NULL,OPEN_EXISTING,0,NULL);
    save();if(lock!=INVALID_HANDLE_VALUE)CloseHandle(lock);
    ck("Real file sharing failure preserves prior INI",lock!=INVALID_HANDLE_VALUE&&dirty&&saveFailed&&hashFile()==before);
    save();ck("Retry writes latest complete tree and gradient",!dirty&&!saveFailed&&foreign()&&treeWire(L"Compact",L"tree2",&dockTree)&&gradWire(L"Compact",L"gradient1"));
    for(int i=0;i<12;i++){
        fixture(i);slot=i;preset(1);snapshot(&expected[i]);
        ck("Each slot persists exact independent DTR2 and CSG1",allSlots(i+1)&&foreign());
    }
    before=hashFile();fixture(17);slot=5;
    failTree=1;preset(1);ck("Slot DTR2 write failure preserves both versions",hashFile()==before&&allSlots(12));
    failGradient=1;preset(1);ck("Slot CSG1 write failure preserves both versions",hashFile()==before&&allSlots(12));
    failFlush=1;preset(1);ck("Slot flush failure preserves all slots",hashFile()==before&&allSlots(12));
    failMove=1;preset(1);ck("Slot publication failure preserves all slots",hashFile()==before&&allSlots(12));
    fixture(5);preset(1);ck("Retry exact slot recovery",allSlots(12));
    // DTR1 is a validated visible tree with no hidden-history promise.
    fixture(2);DTVProjection visible;dtv_project(&dockTree,&visible);
    uint8_t wire[DT_WIRE_BYTES];dt_encode(&visible.visible,wire);save();
    ck("Seed valid DTR1 record",WritePrivateProfileStructW(L"Compact",L"tree2",wire,sizeof wire,ini));
    loadSettings();ck("DTR1 accepted with same visible selection",dockPersist&&!dockOpaque&&dt_equal(&dockTree.canonical,&visible.visible));
    // Malformed future version, then sentinel. No unrelated save may erase them.
    wire[3]='9';WritePrivateProfileStructW(L"Compact",L"tree2",wire,sizeof wire,ini);
    loadSettings();opt.zoom=101;save();
    uint8_t read[DT_WIRE_BYTES];
    ck("Unknown normal wire survives unrelated save byte-for-byte",dockOpaque&&GetPrivateProfileStructW(L"Compact",L"tree2",read,sizeof read,ini)&&!memcmp(wire,read,sizeof wire));
    DTVState old=dockTree;dirty=0;flipMeter(VU);
    ck("Unknown normal record disables destructive tree edit",dockOpaque&&!dirty&&!memcmp(&old,&dockTree,sizeof old));
    WritePrivateProfileStringW(L"Compact",L"tree2",L"~",ini);loadSettings();opt.zoom=102;save();
    WCHAR str[8];GetPrivateProfileStringW(L"Compact",L"tree2",L"",str,8,ini);
    ck("Literal sentinel is preserved, not treated as absence",dockOpaque&&!wcscmp(str,L"~"));
    WritePrivateProfileStringW(L"Compact",L"tree2",NULL,ini);loadSettings();fixture(4);save();
    // Save a valid tree for a different legacy mask to reproduce stale downlevel edits.
    uint8_t mismatched[DT_WIRE_BYTES];DTVState m;dt_one(VU,&m.canonical);m.active=1u<<VU;dtv_encode(&m,mismatched);
    WritePrivateProfileStructW(L"Compact",L"tree2",mismatched,sizeof mismatched,ini);
    loadSettings();opt.zoom=103;save();
    ck("Legacy mask mismatch does not apply or rewrite tree",dockOpaque&&GetPrivateProfileStructW(L"Compact",L"tree2",read,sizeof read,ini)&&!memcmp(mismatched,read,sizeof read));
    WritePrivateProfileStringW(L"Compact",L"tree2",NULL,ini);loadSettings();
    before=hashFile();arrange(1000,300);
    ck("Old-format migration and passive geometry do not write",!dockPersist&&dockTree.active&&hashFile()==before);
    // Unknown optional preset is read-only, and explicit replacement rejected.
    wire[3]='9';WritePrivateProfileStructW(L"PresetTrees2",slots[9],wire,sizeof wire,ini);
    slot=9;before=hashFile();preset(0);
    ck("Unknown preset loads legacy without rewriting slot",GetPrivateProfileStructW(L"PresetTrees2",slots[9],read,sizeof read,ini)&&!memcmp(wire,read,sizeof wire)&&hashFile()==before);
    preset(1);ck("Unknown slot refused replacement",hashFile()==before);
    WritePrivateProfileStructW(L"PresetTrees2",slots[9],expected[9].tree,DT_WIRE_BYTES,ini);
    ck("Restore only synthetic test slot",allSlots(12));
    fixture(3);save();snapshot(&expected[12]);
    FILE *f=fopen("expected.bin","wb");ck("Save expected wire fixture",f&&fwrite(expected,sizeof expected,1,f)==1);
    if(f)fclose(f);
}
static void readPhase(void){
    FILE *f=fopen("expected.bin","rb");ck("Read independently generated expected wire",f&&fread(expected,sizeof expected,1,f)==1);
    if(f)fclose(f);
    DTVState state;dtv_decode(expected[12].tree,DT_WIRE_BYTES,0,&state);
    ck("Fresh process normal canonical/visibility match",dockPersist&&!dockOpaque&&dtv_equal(&dockTree,&state)&&
       gradWire(L"Compact",L"gradient1")&&foreign()&&allSlots(12));
    for(int i=0;i<12;i++){
        slot=i;preset(0);arrange(dockArea().r,dockArea().b);
        dtv_decode(expected[i].tree,DT_WIRE_BYTES,0,&state);
        ck("Fresh process slot recall exact tree, mask and gradient",dtv_equal(&dockTree,&state)&&
           gradWire(L"PresetGradients1",slots[i])&&allSlots(12));
        int hidden=WAVEFORM;DTVState old=dockTree;DTLayout geometry=dockGeom;
        flipMeter(hidden);arrange(dockArea().r,dockArea().b);flipMeter(hidden);arrange(dockArea().r,dockArea().b);
        ck("After reload hidden meter roundtrip retains ratio and geometry",dtv_equal(&old,&dockTree)&&
           !memcmp(geometry.pane,dockGeom.pane,sizeof geometry.pane));
    }
}
int main(int argc,char **argv){
    if(argc!=2||!init())return 3;
    if(!strcmp(argv[1],"write"))writePhase();else if(!strcmp(argv[1],"read"))readPhase();else return 3;
    printf("%d dock profile checks, %d failures\n",checks,bad);return bad!=0;
}
