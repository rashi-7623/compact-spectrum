// Per-user sign-in is independent of visual presets. No shortcut until explicit confirmation.
#include <shlobj.h>
static WCHAR startupPath[MAX_PATH];
static BOOL startsAtLogin;
static void checkStartup(void) {
    WCHAR dir[MAX_PATH];
    if (SUCCEEDED(SHGetFolderPathW(NULL, CSIDL_STARTUP, NULL, 0, dir)) && lstrlenW(dir) < MAX_PATH - 26) {
        lstrcpyW(startupPath, dir);
        lstrcatW(startupPath, L"\\Compact Spectrum.lnk");
        startsAtLogin = GetFileAttributesW(startupPath) != INVALID_FILE_ATTRIBUTES;
    }
}
static BOOL addShortcut(void) {
    IShellLinkW *link = NULL;
    IPersistFile *file = NULL;
    WCHAR path[MAX_PATH];
    DWORD size = GetModuleFileNameW(NULL, path, MAX_PATH);
    if (!size || size >= MAX_PATH) return FALSE;
    HRESULT hr =
        CoCreateInstance(&CLSID_ShellLink, NULL, CLSCTX_INPROC_SERVER, &IID_IShellLinkW, (void **)&link);
    if (SUCCEEDED(hr)) {
        hr = IShellLinkW_SetPath(link, path);
        if (SUCCEEDED(hr)) hr = IShellLinkW_QueryInterface(link, &IID_IPersistFile, (void **)&file);
        if (SUCCEEDED(hr)) {
            hr = IPersistFile_Save(file, startupPath, TRUE);
            IPersistFile_Release(file);
        }
        IShellLinkW_Release(link);
    }
    return SUCCEEDED(hr);
}
static void changeStartup(int on) {
    checkStartup();
    if (startsAtLogin == on) return;
    if (modalMessageBox(panel,
                    on ? L"Start Compact Spectrum when you sign in to Windows?"
                       : L"Remove Compact Spectrum.lnk from your Startup folder?",
                    L"Compact Spectrum", MB_YESNO | MB_DEFBUTTON2) != IDYES)
        return;
    if (!*startupPath || !(on ? addShortcut() : DeleteFileW(startupPath)))
        modalMessageBox(panel, L"Could not update your Startup shortcut.", L"Compact Spectrum", MB_ICONERROR);
    checkStartup();
}

typedef struct {
    Settings settings;
    Options options;
    int primary;
    WCHAR path[2048];
} Preset;
static int slot;
static const char *presetHelp = "Left / Right: slot    Space: save    Enter: load";
static const char *presetHint = "Left / Right: slot    Space: save    Enter: load";
static const WCHAR *slots[] = {L"slot1", L"slot2", L"slot3", L"slot4",  L"slot5",  L"slot6",
                               L"slot7", L"slot8", L"slot9", L"slot10", L"slot11", L"slot12"};
static void preset(int save) {
    // Serialize slot changes with the existing asynchronous profile writer.
    finishSave(1);
    if (writer) {
        modalMessageBox(panel, L"Could not access the presets. Try again.", L"Compact Spectrum", MB_ICONERROR);
        return;
    }
    static Preset p;
    BOOL found = *ini && GetPrivateProfileStructW(L"Presets", slots[slot], &p, sizeof p, ini);
    static CsgBank slotGradients;
    memset(&slotGradients, 0, sizeof slotGradients);
    int gradientStatus = readGradientRecord(ini, L"PresetGradients1", slots[slot], &slotGradients);
    DTVState slotTree;
    int treeStatus=readDockRecord(ini,L"PresetTrees2",slots[slot],&slotTree);
    E2Background slotBackground=e2_defaults();
    E2Record bgStatus=readBackgroundRecord(ini,L"PresetBackground2",slots[slot],&slotBackground);
    DTPPolicy slotPolicy={0};
    int policyStatus=readDockPolicy(ini,L"PresetTrees2",slots[slot],L"PresetDockPolicy1",slots[slot],
                                   treeStatus==1?&slotTree:NULL,&slotPolicy);
    if (save) {
        if(bgStatus==E2_OPAQUE||backgroundRecord==E2_OPAQUE){
            modalMessageBox(panel,L"Unsupported background controls were kept. Preset not replaced.",L"Compact Spectrum",MB_ICONWARNING);
            return;
        }
        if(treeStatus<0||dockOpaque||policyStatus<0){
            modalMessageBox(panel,L"Unsupported layout data was kept. Preset not replaced.",L"Compact Spectrum",MB_ICONWARNING);
            return;
        }
        if (gradientStatus < 0) {
            modalMessageBox(panel, L"Preset has unsupported gradient data. It was not replaced.",
                            L"Compact Spectrum", MB_ICONWARNING);
            return;
        }
        if (found && modalMessageBox(panel, L"Replace this preset?", L"Compact Spectrum",
                                 MB_YESNO | MB_DEFBUTTON2) != IDYES)
            return;
        migrateWorkspaceInk(&work);
        DTRect area=dockArea();
        if(!ensureDock(area))return;
        slotTree=dockTree;slotPolicy=dockPolicy;
        p.settings = opt;
        p.settings.peak = hold;
        p.options = options;
        p.primary = mode;
        lstrcpyW(p.path, background);
        finishSave(1); // A modal confirmation may have processed other messages.
        gradientSnapshot(&slotGradients, &opt, &style, &work, 0x1ff);
        WCHAR temp[MAX_PATH];
        int ok = !writer && prepareProfile(temp);
        if (ok) {
            ok = WritePrivateProfileStructW(L"Presets", slots[slot], &p, sizeof p, temp) &&
                 WritePrivateProfileStructW(L"PresetWorkspace", slots[slot], &work, sizeof work, temp) &&
                 WritePrivateProfileStructW(L"PresetDynamics", slots[slot], &dynamics, sizeof dynamics, temp) &&
                 WritePrivateProfileStructW(L"PresetLayout", slots[slot], &layout, sizeof layout, temp) &&
                 WritePrivateProfileStructW(L"PresetDisplay", slots[slot], &display, sizeof display, temp) &&
                 WritePrivateProfileStructW(L"PresetVisuals", slots[slot], &style, sizeof style, temp);
            if (gradientStatus == 1 || gradientAny(&slotGradients))
                ok &= writeGradientRecord(temp, L"PresetGradients1", slots[slot], &slotGradients);
            else if (gradientRecordStatus(temp, L"PresetGradients1", slots[slot]) != 0)
                ok = 0; // Do not pair new legacy data with concurrently introduced optional data.
            ok &= writeBackgroundRecord(temp,L"PresetBackground2",slots[slot],backgroundValues());
            ok &= writeDockPair(temp,L"PresetTrees2",slots[slot],L"PresetDockPolicy1",slots[slot],&slotTree,slotPolicy,
                                policyStatus==1||slotPolicy.assist||slotPolicy.manual,0);
            ok = publishProfile(temp, ok);
        }
        if (!ok)
            modalMessageBox(panel, L"Could not save the preset.", L"Compact Spectrum", MB_ICONERROR);
        else
            presetHint = "Preset saved locally.";
        return;
    }
    if (!found || !validSettings(p.settings) || !validOptions(p.options) ||
        (unsigned)p.primary >= MODE_COUNT) {
        modalMessageBox(panel, L"Save a preset to this slot first.", L"Compact Spectrum", MB_ICONINFORMATION);
        return;
    }
    if (gradientOpaque && gradientStatus == 1 && gradientAny(&slotGradients)) {
        modalMessageBox(panel, L"Current profile has unsupported gradient data. This gradient preset was not applied.",
                        L"Compact Spectrum", MB_ICONWARNING);
        return;
    }
    if(dockOpaque&&treeStatus==1){
        modalMessageBox(panel,L"Current profile has unsupported layout data. This layout preset was not applied.",
                        L"Compact Spectrum",MB_ICONWARNING);
        return;
    }
    if(dockPolicyOpaque&&policyStatus==1&&(slotPolicy.assist||slotPolicy.manual)){
        modalMessageBox(panel,L"Current profile has unsupported view policy. This layout preset was not applied.",
                        L"Compact Spectrum",MB_ICONWARNING);
        return;
    }
    if(backgroundRecord==E2_OPAQUE&&bgStatus==E2_KNOWN){
        modalMessageBox(panel,L"Current profile has unsupported background controls. Preset not applied.",L"Compact Spectrum",MB_ICONWARNING);
        return;
    }
    p.path[2047] = 0;
    if (!loadMedia(p.path)) {
        modalMessageBox(panel, L"Background unavailable. Current settings kept.", L"Compact Spectrum",
                    MB_ICONWARNING);
        return;
    }
    if(backgroundRecord!=E2_OPAQUE)setBackgroundValues(slotBackground,bgStatus==E2_KNOWN||backgroundRecord==E2_KNOWN);
    Visual v;
    int visualOK = GetPrivateProfileStructW(L"PresetVisuals", slots[slot], &v, sizeof v, ini) && visualValid(v);
    style = visualOK ? v : automatic;
    opt = p.settings;
    Display saved;
    if (GetPrivateProfileStructW(L"PresetDisplay", slots[slot], &saved, sizeof saved, ini) &&
        displayValid(saved))
        display = saved;
    else {
        display = FIXED_DISPLAY;
        upgradeVisual();
    }
    hold = opt.peak;
    Dynamics dyn;
    dynamics =
        GetPrivateProfileStructW(L"PresetDynamics", slots[slot], &dyn, sizeof dyn, ini) && validDynamics(dyn)
            ? dyn
            : DEFAULT_DYNAMICS;
    Arrangement savedLayout;
    layout = GetPrivateProfileStructW(L"PresetLayout", slots[slot], &savedLayout, sizeof savedLayout, ini) &&
                     validLayout(savedLayout)
                 ? savedLayout
                 : (Arrangement){0};
    options = p.options;
    mode = (MeterMode)p.primary;
    int workspaceOK = GetPrivateProfileStructW(L"PresetWorkspace", slots[slot], &work, sizeof work, ini) &&
                      validWorkspace(work);
    if (!workspaceOK) legacyWorkspace();
    migrateWorkspaceInk(&work);
    if (gradientStatus != 1) memset(&slotGradients, 0, sizeof slotGradients);
    gradientAdopt(&slotGradients, (workspaceOK ? 0xff : 0) | (visualOK ? 0x100 : 0));
    int profileOpaque=dockOpaque,profilePolicyOpaque=dockPolicyOpaque,profilePolicyKnown=dockPolicyKnown;
    restoreDockRecord(L"PresetTrees2",slots[slot]);
    int slotOpaque=dockOpaque,slotPolicyOpaque=dockPolicyOpaque;
    dockOpaque=profileOpaque; // Preserve any opaque normal record, not an opaque slot.
    dockPolicyOpaque=profilePolicyOpaque;dockPolicyKnown=profilePolicyKnown;
    if(dockPolicyOpaque)dockPolicy=(DTPPolicy){0};
    dockPersist=!dockOpaque;
    paused=0;wasSilent=0;resetGraph=1;changed();
    presetHint = gradientStatus < 0 ? "Preset loaded with legacy colors; stored gradient unavailable." : "Preset loaded.";
    if(slotOpaque)presetHint="Preset loaded with legacy layout; stored tree unavailable.";
    else if(slotPolicyOpaque)presetHint="Preset layout loaded; unsupported view policy kept.";
    if(bgStatus==E2_OPAQUE)presetHint="Default background controls; unsupported preset data kept.";
    fonts();
    appearance();
    resizeMain(opt.width, opt.height);
    refresh();
}
