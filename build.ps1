param([string]$Output='Compact.exe',[switch]$Test)
$ErrorActionPreference='Stop'
Set-Location $PSScriptRoot
$env:Path="$env:LOCALAPPDATA\Programs\Blood\bin;$env:LOCALAPPDATA\Programs\Blood\llvm\bin;$env:Path"
New-Item -ItemType Directory native -Force | Out-Null
# Blood resolves the native link inputs by .lib name. LLD reads the resource header.
llvm-rc /FO native/icon.lib compact.rc
if($LASTEXITCODE){exit $LASTEXITCODE}
clang -O2 -Wall -Wextra -Wno-missing-field-initializers -c windows.c -o native/meter.obj
if($LASTEXITCODE){exit $LASTEXITCODE}
llvm-ar rcs native/meter.lib native/meter.obj
if($LASTEXITCODE){exit $LASTEXITCODE}
if ($Test) {
    clang -Wall -Wextra -O2 tests/audio_history.c -o native/levels.exe
    if($LASTEXITCODE){exit $LASTEXITCODE}
    & ./native/levels.exe
    if($LASTEXITCODE){exit $LASTEXITCODE}
    clang -std=c11 -O2 -Wall -Wextra -Wno-missing-field-initializers tests/meter_core.c -o native/core.exe
    if($LASTEXITCODE){exit $LASTEXITCODE}
    & ./native/core.exe
    if($LASTEXITCODE){exit $LASTEXITCODE}
    blood test
    if($LASTEXITCODE){exit $LASTEXITCODE}
}
blood build -o $Output
exit $LASTEXITCODE
