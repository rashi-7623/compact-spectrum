# Build a portable Windows archive without replacing a running copy.
$ErrorActionPreference = 'Stop'
Set-Location $PSScriptRoot
$version = [regex]::Match((Get-Content package.blood -Raw), 'version: "([^"]+)"').Groups[1].Value
if (!$version) { throw 'Missing package version' }
$stage = 'native/windows-package'
New-Item -ItemType Directory -Force $stage, 'native/dist' | Out-Null
& ./build.ps1 -Output "$stage/Compact.exe" -Test
if ($LASTEXITCODE) { throw 'Build or tests failed' }
Copy-Item LICENSE "$stage/LICENSE.txt" -Force
Copy-Item CLIENT-README.txt "$stage/README.txt" -Force
$zip = "native/dist/compact-spectrum-$version-alpha-windows-x64.zip"
Compress-Archive -LiteralPath "$stage/Compact.exe", "$stage/LICENSE.txt", "$stage/README.txt" -DestinationPath $zip -Force
Get-FileHash -Algorithm SHA256 $zip
