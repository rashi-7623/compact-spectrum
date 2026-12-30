# Standalone diagnostics. Run from a Windows PowerShell session with Blood installed.
$ErrorActionPreference = 'Stop'
$compiler = Join-Path $env:LOCALAPPDATA 'Programs\Blood\llvm\bin\clang.exe'
if (!(Test-Path -LiteralPath $compiler)) { $compiler = (Get-Command clang.exe).Source }
$exe = Join-Path ([IO.Path]::GetTempPath()) ("compact-" + [guid]::NewGuid() + ".exe")
try {
    & $compiler -O1 "$PSScriptRoot\experience.c" -o $exe -luser32 -lgdi32 -lole32 -luuid -ldwmapi -lcomdlg32 -lshell32 -lgdiplus -lmsimg32 -lmfplat -lmfuuid -lmfreadwrite -lwindowscodecs
    if ($LASTEXITCODE) { throw 'Failed to compile the experience checks' }
    & $exe
    $result = $LASTEXITCODE
} finally {
    if (Test-Path -LiteralPath $exe) { Remove-Item -LiteralPath $exe }
}
exit $result
