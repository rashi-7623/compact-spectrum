// Isolated legacy-profile / full 12-slot palette migration regression.
// Run twice from the same separate directory with LOCALAPPDATA=<cwd>\b2-localappdata.
// No user profile, shown window, real capture, startup change or real dialog.
#define _WIN32_WINNT 0x0A00
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
static int dialogs, errors;
static int WINAPI testBox(HWND h,LPCWSTR text,LPCWSTR title,UINT type) {
    (void)h; (void)text; (void)title;
    dialogs++;
    if(type & MB_ICONERROR) errors++;
    return IDYES;
}
#define MessageBoxW testBox
#define COMPACT_UI_TEST
#include "../windows.c"
#undef MessageBoxW
#include <assert.h>
_Static_assert(sizeof(Paint)==20 && sizeof(Workspace)==216,"legacy binary sizes changed");
static int count,bad;
static void check(const char *name,int yes) {
    printf("%s %s\n",yes?"PASS":"FAIL",name);count++;bad+=!yes;
}
static Workspace fixture(int seed) {
    Workspace w=INITIAL_WORKSPACE;
    w.sensitivity=100+seed*10;
    w.traceMs=60+seed;
    for(int m=0;m<MODE_COUNT;m++){
        w.paint[m]=(Paint){(seed+m)%PAINT_COUNT,(seed+m)&1,
                          {rgb8(50+seed,40+m,23),rgb8(70,m,190),rgb8(90,30,255-seed)}};
    }
    // Ensure an old Ink, explicit Frost reversed, and distinct valid Shared direction.
    w.paint[SCOPE].palette=INK;
    w.paint[WAVEFORM]=(Paint){seed&1?FROST:SHARED,(seed+1)&1,{seed,seed+1,seed+2}};
    return w;
}
static Workspace migrated(int seed) {
    Workspace w=fixture(seed);
    for(int i=0;i<MODE_COUNT;i++)if(w.paint[i].palette==INK)w.paint[i].palette=MONO;
    return w;
}
static int same(Workspace a,Workspace b) {return !memcmp(&a,&b,sizeof a);}
static int getWork(LPCWSTR section,LPCWSTR key,Workspace *w) {
    return GetPrivateProfileStructW(section,key,w,sizeof *w,ini);
}
static int unknown(void) {
    WCHAR s[60];GetPrivateProfileStringW(L"ForeignSection",L"retained",L"",s,60,ini);
    return !wcscmp(s,L"untouched legacy key");
}
static int init(void) {
    WCHAR dir[MAX_PATH],cwd[MAX_PATH];
    if(!GetEnvironmentVariableW(L"LOCALAPPDATA",dir,MAX_PATH)||!GetCurrentDirectoryW(MAX_PATH,cwd))return 0;
    size_t len=wcslen(cwd);
    if(_wcsnicmp(dir,cwd,len)||dir[len]!=L'\\'||wcscmp(dir+len+1,L"b2-localappdata"))return 0;
    loadSettings();
    if(!wcsstr(ini,L"\\b2-localappdata\\CompactSpectrum\\settings.ini"))return 0;
    QueryPerformanceFrequency(&frequency);fonts();
    window=CreateWindowW(L"STATIC",L"B2 hidden fixture",WS_POPUP,0,0,650,300,NULL,NULL,NULL,NULL);
    panel=CreateWindowW(L"STATIC",L"B2 hidden fixture",WS_POPUP,0,0,650,610,NULL,NULL,NULL,NULL);
    return window&&panel&&!IsWindowVisible(window)&&!IsWindowVisible(panel)&&!capture&&!client&&!list;
}
static void writePhase(void) {
    Workspace old=fixture(0),stored;
    check("fresh fixture profile",GetFileAttributesW(ini)==INVALID_FILE_ATTRIBUTES);
    check("write old workspace binary",WritePrivateProfileStructW(L"Compact",L"workspace1",&old,sizeof old,ini));
    check("write opaque unknown section",WritePrivateProfileStringW(L"ForeignSection",L"retained",L"untouched legacy key",ini));
    loadSettings();
    check("old Workspace read resolves Ink only and explicit reverse preserved",same(work,migrated(0)));
    check("loading old Workspace does not rewrite original bytes",getWork(L"Compact",L"workspace1",&stored)&&same(stored,old));
    for(int i=0;i<12;i++){
        Preset pr={.settings=defaults,.options=standard,.primary=(i%MODE_COUNT)};
        Workspace w=fixture(i+1);
        check("seed old slot",WritePrivateProfileStructW(L"Presets",slots[i],&pr,sizeof pr,ini)&&
              WritePrivateProfileStructW(L"PresetWorkspace",slots[i],&w,sizeof w,ini));
    }
    for(int i=0;i<12;i++){
        slot=i;preset(0);
        check("recall legacy slot preserves every non-Ink field",same(work,migrated(i+1))&&mode==i%MODE_COUNT);
        check("recall alone leaves old slot intact",getWork(L"PresetWorkspace",slots[i],&stored)&&same(stored,fixture(i+1)));
        preset(1);
        check("explicit slot save writes migrated exact workspace",getWork(L"PresetWorkspace",slots[i],&stored)&&same(stored,migrated(i+1)));
        int all=1;
        for(int k=0;k<12;k++)all&=getWork(L"PresetWorkspace",slots[k],&stored)&&same(stored,k<=i?migrated(k+1):fixture(k+1));
        check("all 12 independent slots and unknown key preserved",all&&unknown());
    }
    work=migrated(0);mode=WAVEFORM;changed();saveSettings();finishSave(1);
    check("normal isolated profile save retains exact migrated workspace",getWork(L"Compact",L"workspace1",&stored)&&same(stored,migrated(0))&&unknown());
}
static void readPhase(void) {
    check("fresh process reloads saved workspace and mode",same(work,migrated(0))&&mode==WAVEFORM&&unknown());
    for(int i=0;i<12;i++){
        slot=i;preset(0);
        check("fresh process restores migrated slot and explicit direction",same(work,migrated(i+1))&&mode==i%MODE_COUNT);
    }
}
int main(int argc,char **argv) {
    if(argc!=2||!init())return 3;
    if(!strcmp(argv[1],"write")){
        if(GetFileAttributesW(ini)!=INVALID_FILE_ATTRIBUTES)return 4;
        writePhase();
    } else if(!strcmp(argv[1],"read")) readPhase();else return 4;
    finishSave(1);
    check("no error dialogs, real capture or visible windows",!errors&&!capture&&!client&&!list&&!IsWindowVisible(window)&&!IsWindowVisible(panel));
    DestroyWindow(panel);DestroyWindow(window);
    printf("%d checks, %d failed; intercepted confirmations=%d\n",count,bad,dialogs);
    return !!bad;
}
