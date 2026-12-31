// Isolated transaction checks. Failure injection occurs only at the listed
// Win32 API boundary, on one freshly created child profile.
// Run only from a separate test directory with LOCALAPPDATA=<cwd>\tx-localappdata.
// Compile with the same native libraries as tests/windows_ui.c, run write then read.
#define _WIN32_WINNT 0x0A00
#define COBJMACROS
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <stdint.h>
#include <stdio.h>
#include <wchar.h>
static int errorDialogs,confirmDialogs;
static int WINAPI txBox(HWND w,LPCWSTR text,LPCWSTR title,UINT type){
    (void)w;(void)title;
    if(type&MB_ICONERROR)errorDialogs++;
    if((type&MB_YESNO)==MB_YESNO)confirmDialogs++;
    printf("Dialog (not displayed): %ls\n",text);return (type&MB_YESNO)==MB_YESNO?IDYES:IDOK;
}
static LONG failStruct,failCopy,failFlush,failMove,failAttrs,pauseWriter;
static LPCWSTR failSection,failKey;
static WCHAR target[MAX_PATH];
static HANDLE writerReached,writerRelease;
static BOOL WINAPI txWrite(LPCWSTR section,LPCWSTR key,LPVOID data,UINT size,LPCWSTR path){
    if(section&&key&&!wcscmp(section,L"Compact")&&!wcscmp(key,L"workspace1")&&InterlockedExchange(&pauseWriter,0)){
        SetEvent(writerReached);if(WaitForSingleObject(writerRelease,5000)!=WAIT_OBJECT_0)return FALSE;
    }
    if(failSection&&failKey&&section&&key&&!wcscmp(section,failSection)&&!wcscmp(key,failKey)&&InterlockedExchange(&failStruct,0)){
        SetLastError(ERROR_WRITE_FAULT);return FALSE;
    }
    return WritePrivateProfileStructW(section,key,data,size,path);
}
static BOOL WINAPI txCopy(LPCWSTR a,LPCWSTR b,BOOL failIfExists){
    if(InterlockedExchange(&failCopy,0)){SetLastError(ERROR_SHARING_VIOLATION);return FALSE;}
    return CopyFileW(a,b,failIfExists);
}
static BOOL WINAPI txFlush(HANDLE h){
    if(InterlockedExchange(&failFlush,0)){SetLastError(ERROR_WRITE_FAULT);return FALSE;}
    return FlushFileBuffers(h);
}
static BOOL WINAPI txMove(LPCWSTR a,LPCWSTR b,DWORD flags){
    if(InterlockedExchange(&failMove,0)){SetLastError(ERROR_SHARING_VIOLATION);return FALSE;}
    return MoveFileExW(a,b,flags);
}
static DWORD WINAPI txAttrs(LPCWSTR path){
    if(*target&&!wcscmp(path,target)&&InterlockedExchange(&failAttrs,0)){SetLastError(ERROR_ACCESS_DENIED);return INVALID_FILE_ATTRIBUTES;}
    return GetFileAttributesW(path);
}
#define WritePrivateProfileStructW txWrite
#define CopyFileW txCopy
#define FlushFileBuffers txFlush
#define MoveFileExW txMove
#define GetFileAttributesW txAttrs
#define MessageBoxW txBox
#define COMPACT_UI_TEST
#include "../windows.c"
#undef WritePrivateProfileStructW
#undef CopyFileW
#undef FlushFileBuffers
#undef MoveFileExW
#undef GetFileAttributesW
#undef MessageBoxW
static int n,bad;
static void ck(const char *name,int ok){printf("%s %s\n",ok?"PASS":"FAIL",name);n++;bad+=!ok;fflush(stdout);}
static uint64_t hash(void){
    BYTE b[16384];DWORD got;uint64_t v=1469598103934665603ULL;
    HANDLE f=CreateFileW(ini,GENERIC_READ,FILE_SHARE_READ|FILE_SHARE_WRITE|FILE_SHARE_DELETE,NULL,OPEN_EXISTING,0,NULL);
    if(f==INVALID_HANDLE_VALUE)return 0;
    BOOL ok;
    while((ok=ReadFile(f,b,sizeof b,&got,NULL))&&got)for(DWORD i=0;i<got;i++){v^=b[i];v*=1099511628211ULL;}
    CloseHandle(f);return ok?v:0;
}
static int noTemps(void){
    WCHAR glob[MAX_PATH];lstrcpynW(glob,ini,MAX_PATH);WCHAR *slash=wcsrchr(glob,L'\\');if(!slash)return 0;
    lstrcpyW(slash+1,L"CSP*.tmp");
    WIN32_FIND_DATAW fd;HANDLE f=FindFirstFileW(glob,&fd);
    if(f==INVALID_HANDLE_VALUE)return GetLastError()==ERROR_FILE_NOT_FOUND;
    FindClose(f);return 0;
}
static int readProfile(int zoom,int sens,int id){
    Settings s={0};Workspace w={0};
    return GetPrivateProfileStructW(L"Compact",L"settings1",&s,sizeof s,ini)&&
           GetPrivateProfileStructW(L"Compact",L"workspace1",&w,sizeof w,ini)&&
           GetPrivateProfileIntW(L"Compact",L"mode",255,ini)==id&&s.zoom==zoom&&w.sensitivity==sens;
}
static int readSlot(int index,int id,int sens){
    Preset p={0};Workspace w={0};
    return GetPrivateProfileStructW(L"Presets",slots[index],&p,sizeof p,ini)&&
           GetPrivateProfileStructW(L"PresetWorkspace",slots[index],&w,sizeof w,ini)&&p.primary==id&&w.sensitivity==sens;
}
static int unknown(void){
    WCHAR a[80],b[80];
    GetPrivateProfileStringW(L"ForeignSection",L"keep-me",L"",a,80,ini);
    GetPrivateProfileStringW(L"Compact",L"legacy-key",L"",b,80,ini);
    return !wcscmp(a,L"untouched future value")&&!wcscmp(b,L"legacy 123");
}
static void saveCurrent(void){changed();saveSettings();finishSave(1);}
static int unchanged(uint64_t prior){return hash()==prior&&noTemps();}
static DWORD WINAPI releaseLater(LPVOID arg){(void)arg;Sleep(75);SetEvent(writerRelease);return 0;}
static int init(void){
    WCHAR dir[MAX_PATH],cwd[MAX_PATH];if(!GetEnvironmentVariableW(L"LOCALAPPDATA",dir,MAX_PATH)||!GetCurrentDirectoryW(MAX_PATH,cwd))return 0;
    size_t len=wcslen(cwd);
    if(_wcsnicmp(dir,cwd,len)||dir[len]!=L'\\'||wcscmp(dir+len+1,L"tx-localappdata"))return 0;
    loadSettings();lstrcpynW(target,ini,MAX_PATH);
    if(!wcsstr(ini,L"\\tx-localappdata\\CompactSpectrum\\settings.ini"))return 0;
    QueryPerformanceFrequency(&frequency);fonts();
    window=CreateWindowW(L"STATIC",L"",WS_POPUP,0,0,650,300,NULL,NULL,NULL,NULL);
    panel=CreateWindowW(L"STATIC",L"",WS_POPUP,0,0,650,610,NULL,NULL,NULL,NULL);
    return window&&panel&&!IsWindowVisible(window)&&!IsWindowVisible(panel);
}
static void writePhase(void){
    ck("initial profile absent",GetFileAttributesW(ini)==INVALID_FILE_ATTRIBUTES);
    opt.zoom=100;work.sensitivity=130;mode=STEREO;
    failSection=L"Compact";failKey=L"workspace1";failStruct=1;
    saveCurrent();
    ck("first-ever save failure leaves no new inconsistent original",saveFailed&&dirty&&GetFileAttributesW(ini)==INVALID_FILE_ATTRIBUTES&&noTemps());
    saveCurrent();
    ck("initial retry succeeds",!saveFailed&&!dirty&&readProfile(100,130,STEREO)&&noTemps());
    ck("seed independent unknown and legacy keys",WritePrivateProfileStringW(L"ForeignSection",L"keep-me",L"untouched future value",ini)&&
       WritePrivateProfileStringW(L"Compact",L"legacy-key",L"legacy 123",ini));
    opt.zoom=110;work.sensitivity=444;mode=WAVEFORM;saveCurrent();
    ck("second generation preserves both unknown key locations",!saveFailed&&readProfile(110,444,WAVEFORM)&&unknown()&&noTemps());
    uint64_t prior=hash();
    opt.zoom=115;work.sensitivity=345;mode=SCOPE;
    for(int phase=0;phase<4;phase++){
        if(phase==0)failAttrs=1;
        if(phase==1)failCopy=1;
        if(phase==2)failFlush=1;
        if(phase==3)failMove=1;
        saveCurrent();
        printf("Injected %s failure, dirty=%d bytes-same=%d temps-clean=%d\n",
               (const char*[]){"GetFileAttributes","CopyFile","FlushFileBuffers","MoveFileEx"}[phase],dirty,hash()==prior,noTemps());
        ck("failed stage preserves byte-exact original and in-memory changes",
           saveFailed&&dirty&&unchanged(prior)&&readProfile(110,444,WAVEFORM)&&opt.zoom==115&&work.sensitivity==345&&unknown());
    }
    // Real exclusive file handle prevents even the initial copy/read.
    HANDLE lock=CreateFileW(ini,GENERIC_READ,0,NULL,OPEN_EXISTING,0,NULL);
    ck("exclusive child-file handle opened",lock!=INVALID_HANDLE_VALUE);
    saveCurrent();if(lock!=INVALID_HANDLE_VALUE)CloseHandle(lock);
    ck("real source access failure is not treated as empty",saveFailed&&dirty&&unchanged(prior));
    // Real share-read-only handle allows copy but denies replacing original.
    lock=CreateFileW(ini,GENERIC_READ,FILE_SHARE_READ,NULL,OPEN_EXISTING,0,NULL);
    ck("read-share-only child-file handle opened",lock!=INVALID_HANDLE_VALUE);
    saveCurrent();if(lock!=INVALID_HANDLE_VALUE)CloseHandle(lock);
    ck("real replacement sharing denial preserves original bytes",saveFailed&&dirty&&unchanged(prior));
    saveCurrent();
    ck("retry commits latest memory and preserves unknown keys",!saveFailed&&!dirty&&readProfile(115,345,SCOPE)&&unknown()&&noTemps());
    // Slot transaction checks, including failed publish after all records.
    slot=3;work.sensitivity=190;mode=STEREO;preset(1);
    ck("baseline slot4 consistent",readSlot(3,STEREO,190)&&unknown());
    prior=hash();work.sensitivity=370;mode=WAVEFORM;failSection=L"PresetWorkspace";failKey=L"slot4";failStruct=1;
    int e=errorDialogs;preset(1);
    ck("mid-slot write returns failure, no file mixture",errorDialogs==e+1&&unchanged(prior)&&readSlot(3,STEREO,190)&&mode==WAVEFORM&&work.sensitivity==370);
    failFlush=1;e=errorDialogs;preset(1);
    ck("slot flush failure preserves original",errorDialogs==e+1&&unchanged(prior)&&readSlot(3,STEREO,190));
    failMove=1;e=errorDialogs;preset(1);
    ck("slot publish failure preserves original",errorDialogs==e+1&&unchanged(prior)&&readSlot(3,STEREO,190));
    preset(1);
    ck("slot retry commits all fields",readSlot(3,WAVEFORM,370)&&unknown()&&noTemps());
    // Deterministic overlap: older profile writer has copied the source and
    // pauses inside workspace write; newer live state and slot request follow.
    writerReached=CreateEventW(NULL,TRUE,FALSE,NULL);writerRelease=CreateEventW(NULL,TRUE,FALSE,NULL);
    opt.zoom=100;work.sensitivity=222;mode=STEREO;pauseWriter=1;changed();saveSettings();
    int reached=WaitForSingleObject(writerReached,5000)==WAIT_OBJECT_0;
    ck("older asynchronous snapshot actually in flight",reached&&writer!=NULL);
    opt.zoom=140;work.sensitivity=555;mode=LONG_TRACE;changed();slot=11;
    HANDLE releaser=CreateThread(NULL,0,releaseLater,NULL,0,NULL);
    if(!releaser)SetEvent(writerRelease);
    preset(1);
    if(releaser){WaitForSingleObject(releaser,5000);CloseHandle(releaser);}
    ck("preset serialized behind older writer, latest slot and dirty state retained",
       !writer&&dirty&&readProfile(100,222,STEREO)&&readSlot(11,LONG_TRACE,555)&&unknown()&&noTemps());
    saveSettings();finishSave(1);
    ck("subsequent latest profile snapshot preserves latest slot and other presets",
       !dirty&&!saveFailed&&readProfile(140,555,LONG_TRACE)&&readSlot(11,LONG_TRACE,555)&&readSlot(3,WAVEFORM,370)&&unknown()&&noTemps());
    CloseHandle(writerReached);CloseHandle(writerRelease);
    ck("both windows remain hidden",!IsWindowVisible(window)&&!IsWindowVisible(panel));
}
static void readPhase(void){
    ck("new process reads newest profile snapshot, not stale generation",opt.zoom==140&&work.sensitivity==555&&mode==LONG_TRACE);
    ck("new process reads both independent slots and unknown keys",
       readSlot(11,LONG_TRACE,555)&&readSlot(3,WAVEFORM,370)&&unknown());
    slot=3;preset(0);ck("same-process slot recall uses latest saved generation",mode==WAVEFORM&&work.sensitivity==370);
    slot=11;preset(0);ck("slot12 independent latest values intact",mode==LONG_TRACE&&work.sensitivity==555);
    ck("no transaction temp files remain",noTemps());
}
int main(int argc,char**argv){
    if(argc!=2||!init())return 3;
    DWORD attributes=GetFileAttributesW(ini);
    if(!strcmp(argv[1],"write")&&(attributes!=INVALID_FILE_ATTRIBUTES||GetLastError()!=ERROR_FILE_NOT_FOUND)){
        puts("Write test requires a fresh, absent fixture profile");return 5;
    }
    if(!strcmp(argv[1],"write"))writePhase();else if(!strcmp(argv[1],"read"))readPhase();else return 4;
    finishSave(1);DestroyWindow(panel);DestroyWindow(window);
    printf("%d checks, %d failed\n",n,bad);return !!bad;
}