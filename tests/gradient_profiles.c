// Hidden CSG1 integration. Run write/read from one separate working directory
// with LOCALAPPDATA=<cwd>\b3-localappdata. The only dialogs are intercepted.
#define _WIN32_WINNT 0x0A00
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <stdint.h>
#include <stdio.h>
static int errors;
static volatile LONG failWire,failFlush,failMove;
static BOOL WINAPI testWrite(LPCWSTR s,LPCWSTR k,LPVOID p,UINT n,LPCWSTR f){
    if((!wcscmp(k,L"gradient1")||!wcscmp(s,L"PresetGradients1"))&&InterlockedExchange(&failWire,0)){
        SetLastError(ERROR_WRITE_FAULT);return FALSE;
    }
    return WritePrivateProfileStructW(s,k,p,n,f);
}
static BOOL WINAPI testFlush(HANDLE h){
    if(InterlockedExchange(&failFlush,0)){SetLastError(ERROR_WRITE_FAULT);return FALSE;}
    return FlushFileBuffers(h);
}
static BOOL WINAPI testMove(LPCWSTR a,LPCWSTR b,DWORD flags){
    if(InterlockedExchange(&failMove,0)){SetLastError(ERROR_SHARING_VIOLATION);return FALSE;}
    return MoveFileExW(a,b,flags);
}
static int WINAPI testBox(HWND h,LPCWSTR t,LPCWSTR title,UINT type){
    (void)h;(void)t;(void)title;
    if(type&MB_ICONERROR)errors++;
    return IDYES;
}
#define WritePrivateProfileStructW testWrite
#define FlushFileBuffers testFlush
#define MoveFileExW testMove
#define MessageBoxW testBox
#define COMPACT_UI_TEST
#include "../windows.c"
#undef WritePrivateProfileStructW
#undef FlushFileBuffers
#undef MoveFileExW
#undef MessageBoxW
_Static_assert(sizeof(Paint)==20&&sizeof(Workspace)==216&&CSG_WIRE_BYTES==1092,"persisted compatibility");
static int checks, bad;
static void ck(const char *name,int ok){printf("%s %s\n",ok?"PASS":"FAIL",name);checks++;bad+=!ok;}
static int init(void){
    WCHAR dir[MAX_PATH],cwd[MAX_PATH];
    if(!GetEnvironmentVariableW(L"LOCALAPPDATA",dir,MAX_PATH)||!GetCurrentDirectoryW(MAX_PATH,cwd))return 0;
    size_t n=wcslen(cwd);
    if(_wcsnicmp(dir,cwd,n)||dir[n]!=L'\\'||wcscmp(dir+n+1,L"b3-localappdata"))return 0;
    loadSettings();QueryPerformanceFrequency(&frequency);fonts();
    if(!wcsstr(ini,L"\\b3-localappdata\\CompactSpectrum\\settings.ini"))return 0;
    window=CreateWindowW(L"STATIC",L"B3 hidden fixture",WS_POPUP,0,0,650,300,NULL,NULL,NULL,NULL);
    panel=CreateWindowW(L"STATIC",L"B3 hidden fixture",WS_POPUP,0,0,650,610,NULL,NULL,NULL,NULL);
    return window&&panel&&!IsWindowVisible(window)&&!IsWindowVisible(panel)&&!capture&&!client&&!list;
}
static uint64_t hashFile(void){
    BYTE b[8192];DWORD got;uint64_t v=1469598103934665603ULL;
    HANDLE f=CreateFileW(ini,GENERIC_READ,FILE_SHARE_READ|FILE_SHARE_WRITE|FILE_SHARE_DELETE,NULL,OPEN_EXISTING,0,NULL);
    if(f==INVALID_HANDLE_VALUE)return 0;BOOL ok;
    while((ok=ReadFile(f,b,sizeof b,&got,NULL))&&got)for(DWORD i=0;i<got;i++){v^=b[i];v*=1099511628211ULL;}
    CloseHandle(f);return ok?v:0;
}
static int unknownKey(void){
    WCHAR a[40];GetPrivateProfileStringW(L"Extra",L"keep",L"",a,40,ini);
    return !wcscmp(a,L"unchanged");
}
static int raw(LPCWSTR s,LPCWSTR k,uint8_t *wire){return GetPrivateProfileStructW(s,k,wire,CSG_WIRE_BYTES,ini);}
static void saveCurrent(void){changed();saveSettings();finishSave(1);}
static CsgGradient make(int seed,int which){
    CsgGradient g={.kind=CSG_RGB_POS,.count=2+(seed+which*3)%15};
    for(int i=0;i<g.count;i++){
        int pos=i*1000/(g.count-1);if(i&&i<g.count-1)pos+=(seed%8);
        g.stop[i]=(CsgStop){pos, RGB(11+seed+i*5,21+which*50+i*3,240-seed-i*4)};
    }
    return g;
}
static void fixture(int seed){
    gradientClearAll();work=INITIAL_WORKSPACE;style=automatic;opt=defaults;
    mode=seed%MODE_COUNT;opt.zoom=100+seed;work.sensitivity=200+seed;
    int targets[]={WAVEFORM,SCOPE,CSG_GLOBAL};
    for(int j=0;j<3;j++){
        CsgGradient g=make(seed,j);int target=targets[j],reverse=(seed+j)&1;
        if(target==CSG_GLOBAL){
            opt.palette=CUSTOM-1;style.useMid=1;
            opt.start=csg_sample_unchecked(&g,reverse?1:0,vivid);
            style.mid=csg_sample_unchecked(&g,.5,vivid);
            opt.end=csg_sample_unchecked(&g,reverse?0:1,vivid);
            gradientStoreStops(target,&g,reverse);
        }else{
            work.paint[target]=(Paint){CUSTOM,reverse,{csg_sample_unchecked(&g,0,vivid),
                csg_sample_unchecked(&g,.5,vivid),csg_sample_unchecked(&g,1,vivid)}};
            gradientStoreStops(target,&g,0);
        }
    }
    work.paint[STEREO]=(Paint){SHARED,seed&1};
    gradientBind(STEREO,0);
}
static int wireMatches(const CsgBank *b,LPCWSTR s,LPCWSTR k){
    uint8_t a[CSG_WIRE_BYTES],v[CSG_WIRE_BYTES];
    return csg_encode(b,a,sizeof a)&&raw(s,k,v)&&!memcmp(a,v,sizeof a);
}
static int bankEquals(const CsgBank *a,const CsgBank *b){
    uint8_t x[CSG_WIRE_BYTES],y[CSG_WIRE_BYTES];
    return csg_encode(a,x,sizeof x)&&csg_encode(b,y,sizeof y)&&!memcmp(x,y,sizeof x);
}
static uint8_t expected[12][CSG_WIRE_BYTES];
static int allSlots(int n){
    uint8_t v[CSG_WIRE_BYTES];
    for(int i=0;i<n;i++)if(!raw(L"PresetGradients1",slots[i],v)||memcmp(v,expected[i],sizeof v))return 0;
    return 1;
}
static void writePhase(void){
    ck("fresh local fixture",GetFileAttributesW(ini)==INVALID_FILE_ATTRIBUTES);
    fixture(0);saveCurrent();
    ck("known CSG1 atomic initial save",!dirty&&!saveFailed&&wireMatches(&gradientBank,L"Compact",L"gradient1"));
    ck("unknown ordinary key seeded",WritePrivateProfileStringW(L"Extra",L"keep",L"unchanged",ini));
    uint64_t before=hashFile();CsgBank prior=gradientBank;
    pickerBegin(WAVEFORM,0);pickerClose(1);saveSettings();finishSave(1);
    ck("no-op Apply causes no file or bank rewrite",!dirty&&hashFile()==before&&bankEquals(&prior,&gradientBank));
    pickerBegin(WAVEFORM,0);pickerAddGap();pickerFlip();pickerClose(0);saveSettings();finishSave(1);
    ck("Cancel leaves file and canonical bank byte-identical",!dirty&&hashFile()==before&&bankEquals(&prior,&gradientBank));
    fixture(1);
    failWire=1;saveCurrent();ck("normal CSG1 write failure preserves all previous bytes",saveFailed&&dirty&&hashFile()==before);
    failFlush=1;saveCurrent();ck("normal flush failure preserves previous bytes",saveFailed&&dirty&&hashFile()==before);
    failMove=1;saveCurrent();ck("normal replace failure preserves previous bytes",saveFailed&&dirty&&hashFile()==before);
    HANDLE lock=CreateFileW(ini,GENERIC_READ,FILE_SHARE_READ,NULL,OPEN_EXISTING,0,NULL);
    saveCurrent();if(lock!=INVALID_HANDLE_VALUE)CloseHandle(lock);
    ck("real sharing/replace failure preserves previous bytes",lock!=INVALID_HANDLE_VALUE&&saveFailed&&dirty&&hashFile()==before);
    saveCurrent();ck("retry publishes entire latest CSG1 transaction",!saveFailed&&!dirty&&wireMatches(&gradientBank,L"Compact",L"gradient1")&&unknownKey());
    for(int i=0;i<12;i++){
        fixture(i+1);slot=i;preset(1);
        csg_encode(&gradientBank,expected[i],CSG_WIRE_BYTES);
        ck("each preset stores independent full CSG1 and preserves prior slots",wireMatches(&gradientBank,L"PresetGradients1",slots[i])&&allSlots(i+1)&&unknownKey());
    }
    slot=5;before=hashFile();fixture(13);
    failWire=1;preset(1);ck("preset optional write fault preserves all slots and source bytes",hashFile()==before&&allSlots(12));
    failFlush=1;preset(1);ck("preset flush fault preserves all slots and source bytes",hashFile()==before&&allSlots(12));
    failMove=1;preset(1);ck("preset replace fault preserves all slots and source bytes",hashFile()==before&&allSlots(12));
    fixture(6);preset(1);ck("explicit preset retry atomically restores expected wire",allSlots(12));
    // A valid CSG1 entry bound to an old incompatible key must not override a
    // newer old-format edit, and must not delete unrelated valid entries.
    slot=2;Workspace old;
    ck("read old slot workspace",GetPrivateProfileStructW(L"PresetWorkspace",slots[slot],&old,sizeof old,ini));
    Workspace changedOld=old;changedOld.paint[WAVEFORM].stops[0]^=1;
    WritePrivateProfileStructW(L"PresetWorkspace",slots[slot],&changedOld,sizeof changedOld,ini);
    before=hashFile();preset(0);
    ck("exact legacy binding drops only stale target",
       !gradientStored(WAVEFORM)&&gradientStored(SCOPE)&&gradientStored(CSG_GLOBAL)&&hashFile()==before);
    WritePrivateProfileStructW(L"PresetWorkspace",slots[slot],&old,sizeof old,ini);
    // Unknown version and corrupted bytes are not rewritten by recall/save.
    uint8_t wire[CSG_WIRE_BYTES],unknown[CSG_WIRE_BYTES],read[CSG_WIRE_BYTES];
    slot=11;raw(L"PresetGradients1",slots[slot],wire);memcpy(unknown,wire,sizeof unknown);
    csg_put16(unknown+4,2);csg_put32(unknown+sizeof unknown-4,csg_crc32(unknown,sizeof unknown-4));
    WritePrivateProfileStructW(L"PresetGradients1",slots[slot],unknown,sizeof unknown,ini);
    before=hashFile();preset(0);
    ck("unknown preset version falls back, explains unavailable gradient, and is not rewritten",
       !gradientAny(&gradientBank)&&hashFile()==before&&strstr(presetHint,"gradient unavailable"));
    preset(1);ck("unknown optional preset refuses replacement",hashFile()==before&&raw(L"PresetGradients1",slots[slot],read)&&!memcmp(read,unknown,sizeof read));
    WritePrivateProfileStructW(L"PresetGradients1",slots[slot],wire,sizeof wire,ini);
    // Normal profile unknown version and CRC error each survive unrelated save.
    fixture(0);saveCurrent();raw(L"Compact",L"gradient1",wire);
    for(int corrupt=0;corrupt<2;corrupt++){
        memcpy(unknown,wire,sizeof unknown);
        if(corrupt)unknown[20]^=1;else{
            csg_put16(unknown+4,2);csg_put32(unknown+sizeof unknown-4,csg_crc32(unknown,sizeof unknown-4));
        }
        WritePrivateProfileStructW(L"Compact",L"gradient1",unknown,sizeof unknown,ini);
        loadSettings();before=hashFile();
        ck("unsupported normal version/CRC falls back to legacy",gradientOpaque&&!gradientAny(&gradientBank)&&hashFile()==before);
        pickerBegin(WAVEFORM,0);pickerAddGap();pickerClose(1);
        ck("unsupported record blocks gradient Apply without losing data",picking&&picker.hint&&hashFile()==before);
        pickerClose(0);opt.zoom=125;saveCurrent();
        ck("unrelated normal save preserves unsupported record byte-for-byte",!saveFailed&&raw(L"Compact",L"gradient1",read)&&!memcmp(read,unknown,sizeof read)&&unknownKey());
        WritePrivateProfileStructW(L"Compact",L"gradient1",wire,sizeof wire,ini);loadSettings();
    }
    WritePrivateProfileStringW(L"Compact",L"gradient1",L"~",ini);
    loadSettings();opt.zoom=126;saveCurrent();
    WCHAR marker[4];GetPrivateProfileStringW(L"Compact",L"gradient1",L"!",marker,4,ini);
    ck("malformed value equal to missing-key sentinel is retained",gradientOpaque&&!wcscmp(marker,L"~"));
    WritePrivateProfileStructW(L"Compact",L"gradient1",wire,sizeof wire,ini);loadSettings();
    fixture(0);saveCurrent();
    ck("final known record and all twelve slots remain intact",!gradientOpaque&&wireMatches(&gradientBank,L"Compact",L"gradient1")&&allSlots(12)&&unknownKey());
}
static void readPhase(void){
    CsgBank initial=gradientBank;fixture(0);
    ck("new process exact known normal wire and legacy-bound bank",!gradientOpaque&&bankEquals(&initial,&gradientBank)&&unknownKey());
    for(int i=0;i<12;i++){
        fixture(i+1);CsgBank want=gradientBank;slot=i;preset(0);
        ck("new process exact optional bank and all legacy bindings",bankEquals(&want,&gradientBank)&&mode==(i+1)%MODE_COUNT);
        activePaint=STEREO;
        const CsgEntry *g=gradientStored(CSG_GLOBAL);
        int reverse=work.paint[STEREO].reverse^g->global_reverse,good=1;
        for(int k=0;k<512;k++)good&=color(k/511.)==csg_sample_unchecked(&g->gradient,rampIndex(k/511.,reverse)/511.,vivid);
        ck("new process Shared Custom XOR and full LUT",good);
    }
}
// Isolated additional case: five explicit histories, each saved and loaded
// by a new process. Use the actual shared editor and per-meter menu.
typedef struct {
    Paint paint;
    int heatMap;
    CsgEntry record;
    uint32_t lut[512];
} SpectrogramColorState;
static SpectrogramColorState spectrogramState(void){
    SpectrogramColorState s={0};
    s.paint=work.paint[SPECTROGRAM];s.heatMap=style.heatMap;
    s.record=gradientBank.entry[SPECTROGRAM];
    for(int i=0;i<512;i++)s.lut[i]=displayedRamp(SPECTROGRAM,i/511.);
    return s;
}
static int spectrogramSame(const SpectrogramColorState *a,const SpectrogramColorState *b){
    return !memcmp(&a->paint,&b->paint,sizeof a->paint)&&a->heatMap==b->heatMap&&
           !memcmp(&a->record,&b->record,sizeof a->record)&&!memcmp(a->lut,b->lut,sizeof a->lut);
}
static void spectrogramWrite(int scenario){
    ck("fresh isolated profile",GetFileAttributesW(ini)==INVALID_FILE_ATTRIBUTES);
    gradientClearAll();work=INITIAL_WORKSPACE;style=automatic;opt=defaults;
    opt.palette=EMBER-1;work.paint[SPECTROGRAM]=(Paint){SHARED};style.heatMap=0;
    if(scenario){
        ck("select actual local Ember",applyMeterMenu(SPECTROGRAM,10+EMBER)&&
            work.paint[SPECTROGRAM].palette==EMBER&&style.heatMap);
        if(scenario>=3){
            pickerBegin(SPECTROGRAM,0);pickerSetColor(RGB(16,137,214));pickerAdd(319);pickerClose(1);
            ck("actual explicit local Custom",!picking&&work.paint[SPECTROGRAM].palette==CUSTOM&&
                gradientStored(SPECTROGRAM)&&gradientStored(SPECTROGRAM)->has_stops);
        }
        if(scenario==2||scenario==4){
            pickerBegin(SPECTROGRAM,0);pickerFlip();pickerClose(1);
            ck("actual explicit reverse",!picking&&work.paint[SPECTROGRAM].reverse);
        }
    }
    SpectrogramColorState before=spectrogramState();
    pickerBegin(CSG_GLOBAL,1);pickerClose(1);
    SpectrogramColorState noOp=spectrogramState();
    ck("Global no-op leaves exact spectrogram state",spectrogramSame(&before,&noOp)&&opt.palette==EMBER-1);
    pickerBegin(CSG_GLOBAL,1);pickerSetColor(RGB(17,243,91));pickerClose(0);
    SpectrogramColorState cancel=spectrogramState();
    ck("Global Cancel leaves exact spectrogram state",spectrogramSame(&before,&cancel)&&opt.palette==EMBER-1);
    pickerBegin(CSG_GLOBAL,1);pickerSetColor(RGB(243,118,46));pickerClose(1);
    SpectrogramColorState after=spectrogramState();
    ck("Global changed Apply really committed Custom",!picking&&opt.palette==CUSTOM-1&&
        gradientStored(CSG_GLOBAL)&&gradientStored(CSG_GLOBAL)->has_stops);
    if(scenario)
        ck("Local palette/direction/record and all 512 colors unchanged by shared Apply",spectrogramSame(&before,&after));
    else {
        int match=1;activePaint=SPECTROGRAM;
        for(int i=0;i<512;i++)match&=after.lut[i]==color(i/511.);
        ck("Shared fixed Ember changes only to real selected shared palette on Apply",
           before.heatMap==0&&after.heatMap==1&&after.paint.palette==SHARED&&
           !memcmp(&before.paint,&after.paint,sizeof after.paint)&&
           memcmp(before.lut,after.lut,sizeof after.lut)&&match);
    }
    saveCurrent();
    ck("Save exact committed optional gradient and INI",!dirty&&!saveFailed&&wireMatches(&gradientBank,L"Compact",L"gradient1"));
    FILE *f=fopen("spectrogram-expected.bin","wb");
    int wrote=f&&fwrite(&after,sizeof after,1,f)==1;if(f)fclose(f);
    ck("record test oracle for independent process",wrote);
}
static void spectrogramRead(void){
    SpectrogramColorState expected={0},actual=spectrogramState();
    FILE *f=fopen("spectrogram-expected.bin","rb");
    int got=f&&fread(&expected,sizeof expected,1,f)==1;if(f)fclose(f);
    ck("fresh process preserves exact local/shared palette flags, record and all 512 colors",
        got&&opt.palette==CUSTOM-1&&spectrogramSame(&expected,&actual));
}
int main(int argc,char **argv){
    if((argc!=2&&argc!=3)||!init())return 3;
    if(argc==3&&(!strcmp(argv[1],"spectrogram-write")||!strcmp(argv[1],"spectrogram-read"))){
        int scenario=atoi(argv[2]);if(scenario<0||scenario>4)return 4;
        if(!strcmp(argv[1],"spectrogram-write")){
            if(GetFileAttributesW(ini)!=INVALID_FILE_ATTRIBUTES)return 4;
            spectrogramWrite(scenario);
        }else spectrogramRead();
    }else if(argc!=2)return 4;
    else if(!strcmp(argv[1],"write")){
        if(GetFileAttributesW(ini)!=INVALID_FILE_ATTRIBUTES)return 4;
        writePhase();
    }else if(!strcmp(argv[1],"read"))readPhase();else return 4;
    finishSave(1);ck("all fixture windows hidden, no capture/device access",!IsWindowVisible(window)&&!IsWindowVisible(panel)&&!capture&&!client&&!list);
    DestroyWindow(panel);DestroyWindow(window);
    printf("%d checks, %d failures; intercepted error dialogs %d\n",checks,bad,errors);return !!bad;
}
