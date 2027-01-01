param([string]$Output='Compact.exe',[switch]$Test,[switch]$TestUI)
$ErrorActionPreference='Stop'
Set-Location $PSScriptRoot
$env:Path="$env:LOCALAPPDATA\Programs\Blood\bin;$env:LOCALAPPDATA\Programs\Blood\llvm\bin;$env:Path"
New-Item -ItemType Directory native -Force | Out-Null
# Blood resolves the native link inputs by .lib name. LLD reads the resource header.
llvm-rc /FO native/icon.lib compact.rc
if($LASTEXITCODE){exit $LASTEXITCODE}
clang -O2 -Wall -Wextra -Wno-missing-field-initializers -c windows.c -o native/meter.obj
if($LASTEXITCODE){exit $LASTEXITCODE}
# GNU-target clang emits a real stack guard probe for larger native frames.
# Blood uses lld-link, so include the matching installed compiler-runtime
# member when needed instead of disabling stack checks or adding a stub.
function New-MeterArchive([string]$Object, [string]$Archive) {
    $undefined = llvm-nm --undefined-only $Object
    if($LASTEXITCODE){throw 'Could not inspect native object symbols.'}
    $objects = @($Object)
    $dir = Split-Path -Parent $Archive
    if ($undefined -match '\bU\s+___chkstk_ms$') {
        $rtPath = (clang -print-libgcc-file-name).Trim()
        if($LASTEXITCODE -or !(Test-Path -LiteralPath $rtPath -PathType Leaf)){throw 'Clang stack probe runtime not found.'}
        $runtime = (Resolve-Path -LiteralPath $rtPath).Path
        $resPath = (clang -print-resource-dir).Trim()
        if($LASTEXITCODE -or !(Test-Path -LiteralPath $resPath -PathType Container)){throw 'Clang resource directory not found.'}
        $resource = (Resolve-Path -LiteralPath $resPath).Path.TrimEnd('\') + '\'
        $target = (clang -dumpmachine).Trim()
        if($LASTEXITCODE -or $target -ne 'x86_64-w64-windows-gnu' -or
           !$runtime.StartsWith($resource,[StringComparison]::OrdinalIgnoreCase)){
            throw 'Stack probe runtime does not match the installed Windows x64 clang target.'
        }
        $members = llvm-ar t $runtime
        if($LASTEXITCODE -or @($members | Where-Object {$_ -ceq 'chkstk.S.obj'}).Count -ne 1){
            throw 'Matching Clang stack probe archive member not found.'
        }
        Push-Location $dir
        try {
            llvm-ar x $runtime chkstk.S.obj
            if($LASTEXITCODE){throw 'Could not extract the Clang stack probe runtime.'}
        } finally { Pop-Location }
        $probe = Join-Path $dir 'chkstk.S.obj'
        $provided = llvm-nm --defined-only $probe
        if($LASTEXITCODE -or @($provided | Where-Object {$_ -match '\bT\s+___chkstk_ms$'}).Count -ne 1){
            throw 'Clang stack probe object does not define the requested guard symbol.'
        }
        $machine = llvm-readobj --file-headers $Object | Where-Object {$_ -match 'Machine:'}
        if($LASTEXITCODE){throw 'Could not inspect native object architecture.'}
        $rtMachine = llvm-readobj --file-headers $probe | Where-Object {$_ -match 'Machine:'}
        if($LASTEXITCODE -or @($machine).Count -ne 1 -or @($rtMachine).Count -ne 1 -or
           $machine -cne $rtMachine -or $machine -notmatch 'IMAGE_FILE_MACHINE_AMD64'){
            throw 'Stack probe and native object architectures differ.'
        }
        $objects += $probe
    }
    # llvm-ar rcs updates old archives rather than clearing absent members.
    # Recreate only this generated library on every build.
    if (Test-Path -LiteralPath $Archive -PathType Leaf) { Remove-Item -LiteralPath $Archive -Force }
    llvm-ar rcs $Archive @objects
    if($LASTEXITCODE){throw 'Could not create the native archive.'}
}
New-MeterArchive 'native/meter.obj' 'native/meter.lib'
if ($Test) {
    clang -Wall -Wextra -O2 tests/audio_history.c -o native/levels.exe
    if($LASTEXITCODE){exit $LASTEXITCODE}
    & ./native/levels.exe
    if($LASTEXITCODE){exit $LASTEXITCODE}
    clang -std=c11 -O2 -Wall -Wextra -Wno-missing-field-initializers tests/meter_core.c -o native/core.exe
    if($LASTEXITCODE){exit $LASTEXITCODE}
    & ./native/core.exe
    if($LASTEXITCODE){exit $LASTEXITCODE}
    clang -std=c11 -O2 -Wall -Wextra -Werror tests/test_dock_visible.c -o native/dock-tests.exe
    if($LASTEXITCODE){exit $LASTEXITCODE}
    & ./native/dock-tests.exe
    if($LASTEXITCODE){exit $LASTEXITCODE}
    clang -std=c11 -O2 -Wall -Wextra -Werror tests/test_dock_placement.c -o native/dock-placement.exe
    if($LASTEXITCODE){exit $LASTEXITCODE}
    & ./native/dock-placement.exe
    if($LASTEXITCODE){exit $LASTEXITCODE}
    clang -std=c11 -O2 -Wall -Wextra -Werror tests/test_dock_policy.c -o native/dock-policy.exe
    if($LASTEXITCODE){exit $LASTEXITCODE}
    & ./native/dock-policy.exe
    if($LASTEXITCODE){exit $LASTEXITCODE}
    clang -std=c11 -O2 -Wall -Wextra -Werror -pedantic tests/test_background_contrast.c -o native/background-contrast.exe -lm
    if($LASTEXITCODE){exit $LASTEXITCODE}
    & ./native/background-contrast.exe
    if($LASTEXITCODE){exit $LASTEXITCODE}
    clang -std=c11 -O2 -Wall -Wextra -Werror -pedantic tests/test_desktop_policy.c -o native/desktop-policy.exe
    if($LASTEXITCODE){exit $LASTEXITCODE}
    & ./native/desktop-policy.exe
    if($LASTEXITCODE){exit $LASTEXITCODE}
    blood test
    if($LASTEXITCODE){exit $LASTEXITCODE}
}
if ($TestUI) {
    clang -O1 tests/windows_ui.c -o native/ui-test.exe -luser32 -lgdi32 -lole32 -luuid -ldwmapi -lcomdlg32 -lshell32 -lgdiplus -lmsimg32 -lmfplat -lmfuuid -lmfreadwrite -lwindowscodecs
    if($LASTEXITCODE){exit $LASTEXITCODE}
    & ./native/ui-test.exe
    if($LASTEXITCODE){exit $LASTEXITCODE}
    & ./tests/experience.ps1
    if($LASTEXITCODE){exit $LASTEXITCODE}
}
blood build -o $Output
exit $LASTEXITCODE
