// Opt-in hidden DTR2 storage test. Run write/read in a fresh directory with
// LOCALAPPDATA=<cwd>\dock-localappdata. No ordinary profile access.
#define _WIN32_WINNT 0x0A00
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <stdint.h>
#include <stdio.h>
static volatile LONG failTree,failGradient,failPolicy,failBackground,failMove,failFlush;
static BOOL WINAPI testWrite(LPCWSTR s,LPCWSTR k,LPVOID p,UINT n,LPCWSTR f){
    if((!wcscmp(k,L"tree2")||!wcscmp(s,L"PresetTrees2"))&&InterlockedExchange(&failTree,0))return FALSE;
    if((!wcscmp(k,L"gradient1")||!wcscmp(s,L"PresetGradients1"))&&InterlockedExchange(&failGradient,0))return FALSE;
    if((!wcscmp(k,L"dockPolicy1")||!wcscmp(s,L"PresetDockPolicy1"))&&InterlockedExchange(&failPolicy,0))return FALSE;
    if((!wcscmp(k,L"background2")||!wcscmp(s,L"PresetBackground2"))&&InterlockedExchange(&failBackground,0))return FALSE;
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
    DTPPlan p;int source=meterList[meterCount-1];
    if(dtp_preview_drop(&dockTree,dockPolicy,(DTDrop){source,SPECTRUM,DT_ZONE_BOTTOM,-1,350000},dockArea(),dockScale(),&p)==DT_OK)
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
// Optional view policy must publish with the same DTR2 and CSG1 snapshot,
// never retroactively pair an unsupported/stale raw record with a new tree.
typedef struct {
    Sample sample;
    uint8_t policy[DTP_WIRE_BYTES];
    DTRect panes[DT_METERS];
} PolicySample;
static PolicySample policyExpected[13];
static void policyFixture(int seed,int assisted){
    fixture(seed);
    opt.width=1747;opt.height=795;opt.zoom=80;dpi=1;fonts();
    SetWindowPos(window,NULL,0,0,1747,795,SWP_NOZORDER|SWP_NOMOVE|SWP_NOACTIVATE);
    DTRect a=dockArea(),rr[DT_METERS]={0};DTTree tree,next;
    int first=assisted?LEVELS:WAVEFORM,left=assisted?100:600;
    rr[first]=(DTRect){0,0,left,795};rr[SPECTRUM]=(DTRect){left,0,1747,795};
    if(dt_from_legacy_rects(rr,(1u<<first)|(1u<<SPECTRUM),a,DT_ROW,0,&tree)!=DT_OK){ck("fixture",0);return;}
    if(assisted&&dtv_insert_home(&tree,dt_find(&tree,LEVELS),WAVEFORM,DT_X,1,750000,&next)!=DT_OK){ck("fixture",0);return;}
    dockTree=(DTVState){assisted?next:tree,(1u<<first)|(1u<<SPECTRUM)};
    dockPolicy=(DTPPolicy){0};dockOpaque=dockPolicyOpaque=0;dockPersist=1;
    publishDockOrder();dockGeomValid=0;arrange(1747,795);
    DTPPlan p;
    if(dtp_preview_resize(&dockTree,dockPolicy,dockGeom.divider[0].node,assisted?75+seed%12:77+seed%12,
                          a,dockScale(),&p)!=DT_OK||!dockAccept(&p,-1)){ck("fixture resize",0);return;}
    arrange(1747,795);
    if(!assisted){flipMeter(WAVEFORM);arrange(1747,795);}
    flipMeter(WAVEFORM);arrange(1747,795);
    ck("Fixture actual assist/manual derived policy is explicit",assisted?(dockPolicy.assist&(1u<<WAVEFORM))!=0:
       (dockPolicy.manual&(1u<<WAVEFORM))!=0);
}
static void policySnapshot(PolicySample *s){
    snapshot(&s->sample);
    ck("Encode exact paired policy",dtp_encode(&dockTree,dockPolicy,s->policy)==DT_OK);
    memcpy(s->panes,dockGeom.pane,sizeof s->panes);
}
static int policyBytes(LPCWSTR section,LPCWSTR key,const uint8_t *want){
    uint8_t wire[DTP_WIRE_BYTES];
    return GetPrivateProfileStructW(section,key,wire,sizeof wire,ini)&&!memcmp(wire,want,sizeof wire);
}
static int policySlots(int count){
    for(int i=0;i<count;i++){
        uint8_t t[DT_WIRE_BYTES],g[CSG_WIRE_BYTES];
        if(!GetPrivateProfileStructW(L"PresetTrees2",slots[i],t,sizeof t,ini)||
           !GetPrivateProfileStructW(L"PresetGradients1",slots[i],g,sizeof g,ini)||
           memcmp(t,policyExpected[i].sample.tree,sizeof t)||memcmp(g,policyExpected[i].sample.grad,sizeof g)||
           !policyBytes(L"PresetDockPolicy1",slots[i],policyExpected[i].policy))return 0;
    }
    return 1;
}
static int policyMatches(const PolicySample *s){
    uint8_t t[DT_WIRE_BYTES],p[DTP_WIRE_BYTES];
    return dtv_encode(&dockTree,t)==DT_OK&&dtp_encode(&dockTree,dockPolicy,p)==DT_OK&&
        !memcmp(t,s->sample.tree,sizeof t)&&!memcmp(p,s->policy,sizeof p)&&
        !memcmp(dockGeom.pane,s->panes,sizeof s->panes);
}
static void policyWrite(void){
    ck("Fresh local fixture",GetFileAttributesW(ini)==INVALID_FILE_ATTRIBUTES);
    policyFixture(0,1);save();policySnapshot(&policyExpected[12]);
    ck("Normal atomic DTP1 DTR2 CSG1 publication",!saveFailed&&!dirty&&dockPolicyKnown&&
       policyBytes(L"Compact",L"dockPolicy1",policyExpected[12].policy)&&
       treeWire(L"Compact",L"tree2",&dockTree)&&gradWire(L"Compact",L"gradient1"));
    ck("Seed unrelated key",WritePrivateProfileStringW(L"Foreign",L"keep",L"unchanged",ini));
    uint64_t before=hashFile();policyFixture(1,0);
    failPolicy=1;save();ck("Normal DTP1 partial write rolls back all old records",dirty&&saveFailed&&hashFile()==before);
    failTree=1;save();ck("Normal DTR2 partial write rolls back all old records",dirty&&saveFailed&&hashFile()==before);
    failGradient=1;save();ck("Normal CSG1 partial write rolls back all old records",dirty&&saveFailed&&hashFile()==before);
    failFlush=1;save();ck("Normal flush rolls back all old records",dirty&&saveFailed&&hashFile()==before);
    failMove=1;save();ck("Normal replace rolls back all old records",dirty&&saveFailed&&hashFile()==before);
    save();policySnapshot(&policyExpected[12]);
    ck("Retry publishes latest complete DTP1/DTR2/CSG1",!dirty&&!saveFailed&&foreign()&&
       policyBytes(L"Compact",L"dockPolicy1",policyExpected[12].policy)&&
       treeWire(L"Compact",L"tree2",&dockTree)&&gradWire(L"Compact",L"gradient1"));
    for(int i=0;i<12;i++){
        policyFixture(i,i%2);slot=i;preset(1);policySnapshot(&policyExpected[i]);
        ck("Each physical slot has independent exact DTP1/DTR2/CSG1",policySlots(i+1)&&foreign());
    }
    before=hashFile();policyFixture(17,1);slot=5;
    failPolicy=1;preset(1);ck("Preset DTP1 write failure retains all old slots/records",hashFile()==before&&policySlots(12));
    failTree=1;preset(1);ck("Preset DTR2 write failure retains all old slots/records",hashFile()==before&&policySlots(12));
    failGradient=1;preset(1);ck("Preset CSG1 write failure retains all old slots/records",hashFile()==before&&policySlots(12));
    failFlush=1;preset(1);ck("Preset flush failure retains all old slots/records",hashFile()==before&&policySlots(12));
    failMove=1;preset(1);ck("Preset replace failure retains all old slots/records",hashFile()==before&&policySlots(12));
    policyFixture(5,1);preset(1);ck("Preset retry restores exact slot",policySlots(12));
    // Restore the known normal original before exercising isolated downlevel
    // or future-version input. These writes belong only to the test fixture.
    policyFixture(7,1);save();policySnapshot(&policyExpected[12]);
    uint8_t badWire[DTP_WIRE_BYTES];memcpy(badWire,policyExpected[12].policy,sizeof badWire);badWire[3]='9';
    WritePrivateProfileStructW(L"Compact",L"dockPolicy1",badWire,sizeof badWire,ini);loadSettings();arrange(1747,795);
    ck("Future normal DTP version is opaque with unassisted fallback",dockPolicyOpaque&&!dockPolicyKnown&&
       !dockPolicy.assist&&!dockPolicy.manual&&dt_w(dockGeom.plot[WAVEFORM])<418);
    opt.zoom=81;save();ck("Unrelated save preserves exact future DTP raw record",!saveFailed&&policyBytes(L"Compact",L"dockPolicy1",badWire));
    flipMeter(WAVEFORM);arrange(1747,795);flipMeter(WAVEFORM);arrange(1747,795);save();
    ck("Basic edits preserve opaque policy and never create unpersistable assistance",!saveFailed&&dockPolicyOpaque&&
       !dockPolicy.assist&&!dockPolicy.manual&&policyBytes(L"Compact",L"dockPolicy1",badWire));
    before=hashFile();slot=5;preset(0);
    ck("Nonzero policy preset cannot overwrite opaque normal policy",hashFile()==before&&dockPolicyOpaque&&!dockPolicy.assist&&!dockPolicy.manual);
    for(int kind=0;kind<3;kind++){
        memcpy(badWire,kind==1?policyExpected[1].policy:policyExpected[12].policy,sizeof badWire);
        if(kind==0)badWire[139]^=1;
        size_t size=kind==2?sizeof badWire-1:sizeof badWire;
        WritePrivateProfileStructW(L"Compact",L"dockPolicy1",badWire,(UINT)size,ini);loadSettings();save();
        uint8_t got[DTP_WIRE_BYTES]={0};
        ck("Corrupt CRC, wrong exact binding or short policy is kept byte-for-byte",dockPolicyOpaque&&
            !dockPolicy.assist&&!dockPolicy.manual&&!saveFailed&&
            GetPrivateProfileStructW(L"Compact",L"dockPolicy1",got,(UINT)size,ini)&&!memcmp(got,badWire,size));
    }
    WritePrivateProfileStringW(L"Compact",L"dockPolicy1",L"~",ini);loadSettings();save();
    WCHAR sentinel[8];GetPrivateProfileStringW(L"Compact",L"dockPolicy1",L"",sentinel,8,ini);
    ck("Literal sentinel is opaque, not absent",dockPolicyOpaque&&!wcscmp(sentinel,L"~"));
    WritePrivateProfileStringW(L"Compact",L"dockPolicy1",NULL,ini);loadSettings();
    before=hashFile();arrange(1747,795);saveSettings();finishSave(1);
    ck("Legacy missing optional record stays absent without an explicit change",!dockPolicyKnown&&!dockPolicyOpaque&&
       !dockPolicy.assist&&!dockPolicy.manual&&hashFile()==before);
    opt.zoom=80;fonts();save();
    DTPPolicy fallback={0};
    ck("Unrelated ordinary save of legacy DTR2 does not manufacture DTP1",
       readDockPolicy(ini,L"Compact",L"tree2",L"Compact",L"dockPolicy1",&dockTree,&fallback)==0);
    // Opaque slot can be recalled with legacy view, but not overwritten.
    memcpy(badWire,policyExpected[9].policy,sizeof badWire);badWire[3]='9';
    WritePrivateProfileStructW(L"PresetDockPolicy1",slots[9],badWire,sizeof badWire,ini);
    slot=9;before=hashFile();preset(0);
    ck("Opaque slot loads basic view and does not rewrite saved record",hashFile()==before&&
       !dockPolicy.assist&&!dockPolicy.manual&&policyBytes(L"PresetDockPolicy1",slots[9],badWire));
    preset(1);ck("Opaque slot replacement refused",hashFile()==before);
    WritePrivateProfileStructW(L"PresetDockPolicy1",slots[9],policyExpected[9].policy,DTP_WIRE_BYTES,ini);
    ck("All twelve exact paired slot records remain",policySlots(12));
    policyFixture(7,1);save();policySnapshot(&policyExpected[12]);
    FILE *f=fopen("policy-expected.bin","wb");ck("Save paired independent-process oracle",f&&fwrite(policyExpected,sizeof policyExpected,1,f)==1);
    if(f)fclose(f);
}
static void policyRead(void){
    FILE *f=fopen("policy-expected.bin","rb");ck("Read separate process paired oracle",f&&fread(policyExpected,sizeof policyExpected,1,f)==1);
    if(f)fclose(f);
    SetWindowPos(window,NULL,0,0,1747,795,SWP_NOZORDER|SWP_NOMOVE|SWP_NOACTIVATE);fonts();arrange(1747,795);
    ck("Normal fresh process exact DTP1 DTR2 geometry and CSG1",dockPolicyKnown&&!dockPolicyOpaque&&
        policyMatches(&policyExpected[12])&&gradWire(L"Compact",L"gradient1")&&foreign()&&policySlots(12));
    for(int i=0;i<12;i++){
        slot=i;preset(0);
        // A physical monitor may limit restored dimensions. Recreate the
        // same diagnostic area before measuring the exact stored view.
        SetWindowPos(window,NULL,0,0,1747,795,SWP_NOZORDER|SWP_NOMOVE|SWP_NOACTIVATE);arrange(1747,795);
        ck("Fresh process slot restores exact bound policy, canonical and actual geometry",policyMatches(&policyExpected[i])&&
            gradWire(L"PresetGradients1",slots[i])&&policySlots(12));
        flipMeter(WAVEFORM);arrange(1747,795);flipMeter(WAVEFORM);arrange(1747,795);
        ck("Re-enable saved assisted/manual Waveform reproduces exact effective view",policyMatches(&policyExpected[i]));
    }
}
static void policyHiddenWrite(void){
    ck("Fresh local hidden-manual fixture",GetFileAttributesW(ini)==INVALID_FILE_ATTRIBUTES);
    policyFixture(0,0);PolicySample visible,hidden;policySnapshot(&visible);
    flipMeter(WAVEFORM);arrange(1747,795);save();policySnapshot(&hidden);
    ck("Manual protected hidden Waveform saved before exit",!dirty&&!saveFailed&&dockPolicyKnown&&
       !(dockTree.active&(1u<<WAVEFORM))&&(dockPolicy.manual&(1u<<WAVEFORM))&&
       policyBytes(L"Compact",L"dockPolicy1",hidden.policy));
    FILE *f=fopen("hidden-policy-expected.bin","wb");
    ck("Save hidden/visible return oracle",f&&fwrite(&hidden,sizeof hidden,1,f)==1&&fwrite(&visible,sizeof visible,1,f)==1);
    if(f)fclose(f);
}
static void policyHiddenRead(void){
    PolicySample hidden={0},visible={0};
    FILE *f=fopen("hidden-policy-expected.bin","rb");
    int ok=f&&fread(&hidden,sizeof hidden,1,f)==1&&fread(&visible,sizeof visible,1,f)==1;if(f)fclose(f);
    SetWindowPos(window,NULL,0,0,1747,795,SWP_NOZORDER|SWP_NOMOVE|SWP_NOACTIVATE);fonts();arrange(1747,795);
    ck("Fresh process manual bit survives while Waveform is still hidden",ok&&dockPolicyKnown&&policyMatches(&hidden));
    flipMeter(WAVEFORM);arrange(1747,795);
    ck("First ON after hidden restart restores exact manual77 geometry",dt_w(dockGeom.plot[WAVEFORM])==77&&policyMatches(&visible));
    flipMeter(VU);arrange(1747,795);flipMeter(VU);arrange(1747,795);
    ck("Other meter does not remove visible manual bit after restart",dt_w(dockGeom.plot[WAVEFORM])==77&&
       dockPolicy.manual&(1u<<WAVEFORM));
}
static E2Background bgExpected[13];
static int bgEqual(E2Background a,E2Background b){return a.darkness==b.darkness&&a.opacity==b.opacity;}
static E2Background bgSeed(int i){return (E2Background){(i*13+17)%101,(i*31+50)%101};}
static int bgWire(LPCWSTR s,LPCWSTR k,E2Background expected){
    E2Background v;return readBackgroundRecord(ini,s,k,&v)==E2_KNOWN&&bgEqual(v,expected);
}
static int bgSlots(int count){
    for(int i=0;i<count;i++)if(!bgWire(L"PresetBackground2",slots[i],bgExpected[i]))return 0;
    return policySlots(count);
}
static void bgFixture(int i){
    policyFixture(i,i%2);setBackgroundValues(bgSeed(i),1);
    // Explicitly chosen local and inherited palettes must survive.
    work.paint[STEREO]=(Paint){EMBER};work.paint[SCOPE]=(Paint){SHARED};
    opt.opacity=83;style.desktopOpacity=67;
}
static void bgWrite(void){
    ck("New profile default Mono and 50/100",backgroundRecord==E2_MISSING&&bgEqual(backgroundValues(),e2_defaults())&&
        work.paint[STEREO].palette==MONO&&work.paint[SCOPE].palette==MONO);
    // Legacy existing settings without Workspace or optional record.
    WritePrivateProfileStringW(L"Foreign",L"keep",L"unchanged",ini);
    loadSettings();
    ck("Legacy no Workspace preserves inherited scope/stereo",work.paint[STEREO].palette==SHARED&&work.paint[SCOPE].palette==SHARED);
    opt.zoom=81;save();E2Background absent;
    ck("Legacy mere save does not create background optional data",readBackgroundRecord(ini,L"Compact",L"background2",&absent)==E2_MISSING);
    for(int i=0;i<12;i++){
        bgFixture(i);bgExpected[i]=bgSeed(i);slot=i;preset(1);policySnapshot(&policyExpected[i]);
        ck("Slot BGD1+DTR2/DTP1/CSG1 pair with palette and opacity",bgSlots(i+1)&&foreign());
    }
    bgFixture(12);bgExpected[12]=bgSeed(12);save();policySnapshot(&policyExpected[12]);
    ck("Normal current atomic four extension record",!dirty&&!saveFailed&&bgWire(L"Compact",L"background2",bgExpected[12])&&
       policyBytes(L"Compact",L"dockPolicy1",policyExpected[12].policy)&&treeWire(L"Compact",L"tree2",&dockTree)&&gradWire(L"Compact",L"gradient1"));
    uint64_t before=hashFile();
    bgFixture(17);failBackground=1;save();
    ck("Normal BGD1 partial failure leaves all bytes old and retry dirty",dirty&&saveFailed&&hashFile()==before&&bgSlots(12));
    failTree=1;save();ck("Normal DTR2 partial failure does not publish new BGD1",dirty&&saveFailed&&hashFile()==before);
    failPolicy=1;save();ck("Normal DTP1 partial failure does not publish new BGD1",dirty&&saveFailed&&hashFile()==before);
    failGradient=1;save();ck("Normal CSG1 partial failure does not publish new BGD1",dirty&&saveFailed&&hashFile()==before);
    failFlush=1;save();ck("Normal flush failure exact rollback",dirty&&saveFailed&&hashFile()==before);
    failMove=1;save();ck("Normal replace failure exact rollback",dirty&&saveFailed&&hashFile()==before);
    bgFixture(12);save();ck("Normal latest retry exact",!dirty&&!saveFailed&&bgWire(L"Compact",L"background2",bgExpected[12])&&bgSlots(12));
    before=hashFile();bgFixture(17);slot=3;failBackground=1;preset(1);
    ck("Preset BGD1 fault preserves all 12 records and old active data",hashFile()==before&&bgSlots(12));
    failTree=1;preset(1);ck("Preset DTR2 fault leaves BGD1 old",hashFile()==before&&bgSlots(12));
    failPolicy=1;preset(1);ck("Preset DTP1 fault leaves BGD1 old",hashFile()==before&&bgSlots(12));
    failGradient=1;preset(1);ck("Preset CSG1 fault leaves BGD1 old",hashFile()==before&&bgSlots(12));
    failMove=1;preset(1);ck("Preset replace failure leaves all slots intact",hashFile()==before&&bgSlots(12));
    bgFixture(3);preset(1);ck("Preset retry exact",bgSlots(12));
    uint8_t bad[E2_RECORD_SIZE]={'B','G','D','9',16,33,0,0},read[E2_RECORD_SIZE];
    WritePrivateProfileStructW(L"Compact",L"background2",bad,sizeof bad,ini);loadSettings();opt.zoom=82;save();
    ck("Unknown future normal BGD kept with safe 50/100",backgroundRecord==E2_OPAQUE&&bgEqual(backgroundValues(),e2_defaults())&&
        GetPrivateProfileStructW(L"Compact",L"background2",read,sizeof read,ini)&&!memcmp(bad,read,sizeof bad));
    slot=1;before=hashFile();preset(1);preset(0);
    ck("Unknown normal refuses destructive preset replacement/apply",hashFile()==before&&backgroundRecord==E2_OPAQUE);
    WritePrivateProfileStringW(L"Compact",L"background2",L"~",ini);loadSettings();save();
    WCHAR str[8];GetPrivateProfileStringW(L"Compact",L"background2",L"",str,8,ini);
    ck("Literal sentinel kept, not mistaken for absent",backgroundRecord==E2_OPAQUE&&!wcscmp(str,L"~"));
    WritePrivateProfileStringW(L"Compact",L"background2",NULL,ini);loadSettings();
    ck("Missing record defaults and editable",backgroundRecord==E2_MISSING&&bgEqual(backgroundValues(),e2_defaults()));
    WritePrivateProfileStructW(L"PresetBackground2",slots[7],bad,sizeof bad,ini);slot=7;before=hashFile();preset(0);
    ck("Future slot uses display-safe defaults, raw slot stays",hashFile()==before&&bgEqual(backgroundValues(),e2_defaults())&&
        GetPrivateProfileStructW(L"PresetBackground2",slots[7],read,sizeof read,ini)&&!memcmp(bad,read,sizeof bad));
    preset(1);ck("Future slot cannot be overwritten",hashFile()==before);
    e2_encode(bgExpected[7],E2_KNOWN,read,sizeof read);
    WritePrivateProfileStructW(L"PresetBackground2",slots[7],read,sizeof read,ini);
    ck("All twelve four-extension records retained",bgSlots(12));
    bgFixture(12);save();policySnapshot(&policyExpected[12]);
    // Read-only exclusive sharing failure must not be classified as absent.
    HANDLE exclusive=CreateFileW(ini,GENERIC_READ,0,NULL,OPEN_EXISTING,0,NULL);
    if(exclusive!=INVALID_HANDLE_VALUE){
        ck("Inaccessible profile optional state is OPAQUE",readBackgroundRecord(ini,L"Compact",L"background2",&absent)==E2_OPAQUE);
        CloseHandle(exclusive);
    }else ck("Inaccessible profile fixture",0);
    FILE *f=fopen("background-expected.bin","wb");
    ck("Independent-process exact oracle",f&&fwrite(bgExpected,sizeof bgExpected,1,f)==1&&fwrite(policyExpected,sizeof policyExpected,1,f)==1);
    if(f)fclose(f);
}
static void bgRead(void){
    FILE *f=fopen("background-expected.bin","rb");
    ck("New process exact oracle",f&&fread(bgExpected,sizeof bgExpected,1,f)==1&&fread(policyExpected,sizeof policyExpected,1,f)==1);if(f)fclose(f);
    SetWindowPos(window,NULL,0,0,1747,795,SWP_NOZORDER|SWP_NOMOVE|SWP_NOACTIVATE);fonts();arrange(1747,795);
    ck("Fresh normal load exact D/O, both whole alpha, explicit palettes",backgroundRecord==E2_KNOWN&&bgEqual(backgroundValues(),bgExpected[12])&&
        opt.opacity==83&&style.desktopOpacity==67&&work.paint[STEREO].palette==EMBER&&work.paint[SCOPE].palette==SHARED&&policyMatches(&policyExpected[12]));
    for(int i=0;i<12;i++){slot=i;preset(0);SetWindowPos(window,NULL,0,0,1747,795,SWP_NOZORDER|SWP_NOMOVE|SWP_NOACTIVATE);arrange(1747,795);
        ck("Fresh process slot exact D/O, whole alpha, local/shared choices, DTR2/DTP1",bgEqual(backgroundValues(),bgExpected[i])&&
           opt.opacity==83&&style.desktopOpacity==67&&work.paint[STEREO].palette==EMBER&&work.paint[SCOPE].palette==SHARED&&policyMatches(&policyExpected[i])&&bgSlots(12));
    }
    ck("Reset Mono default local, unaffected custom explicit slot records",(resetVisual(&style,SCOPE),work.paint[SCOPE].palette==MONO)&&bgSlots(12));
    // An old desktop request is recognized, then cleared safely without
    // renderer creation or altering the saved user placement/presets.
    WritePrivateProfileStringW(L"Compact",L"desktop",L"1",ini);loadSettings();
    ck("Legacy desktop ID read but no implicit renderer startup",restoreLock&&!locked);
    desktopRestoreSavedRequest();save();
    ck("Persisted Desktop request clears to Window without touching paired extension slots",!restoreLock&&!locked&&
        GetPrivateProfileIntW(L"Compact",L"desktop",9,ini)==0&&bgWire(L"Compact",L"background2",bgExpected[12])&&bgSlots(12));

}

int main(int argc,char **argv){
    if(argc!=2||!init())return 3;
    if(!strcmp(argv[1],"write"))writePhase();else if(!strcmp(argv[1],"read"))readPhase();
    else if(!strcmp(argv[1],"policy-write"))policyWrite();else if(!strcmp(argv[1],"policy-read"))policyRead();
    else if(!strcmp(argv[1],"background-write"))bgWrite();else if(!strcmp(argv[1],"background-read"))bgRead();
    else if(!strcmp(argv[1],"hidden-write"))policyHiddenWrite();else if(!strcmp(argv[1],"hidden-read"))policyHiddenRead();else return 3;
    printf("%d dock profile checks, %d failures\n",checks,bad);return bad!=0;
}
