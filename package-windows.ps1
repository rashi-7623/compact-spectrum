# Build a portable Windows archive without replacing a running copy.
[CmdletBinding(DefaultParameterSetName='Release')]
param(
    [Parameter(ParameterSetName='Release')][string]$Thumbprint,
    [Parameter(ParameterSetName='Release')][uri]$TimestampServer,
    [Parameter(Mandatory,ParameterSetName='Test')][switch]$TestOnly
)
$ErrorActionPreference = 'Stop'
Set-Location $PSScriptRoot
$sign = $PSBoundParameters.ContainsKey("Thumbprint") -or $PSBoundParameters.ContainsKey("TimestampServer")
if ($sign) {
    if ($Thumbprint -notmatch '^[a-fA-F0-9]{40}$' -or !$TimestampServer -or
        $TimestampServer.Scheme -notin 'http','https') {
        throw 'Signing requires both -Thumbprint and -TimestampServer.'
    }
    $cert = Get-ChildItem Cert:\CurrentUser\My -CodeSigningCert |
        Where-Object { $_.Thumbprint -eq $Thumbprint -and $_.HasPrivateKey -and $_.Verify() }
    if (!$cert) { throw 'No trusted code-signing certificate with a private key found.' }
}
$version = [regex]::Match((Get-Content package.blood -Raw), 'version: "([^"]+)"').Groups[1].Value
if (!$version) { throw 'Missing package version' }
$stage = "native/windows-package/$([guid]::NewGuid())"
New-Item -ItemType Directory -Force $stage | Out-Null
& ./build.ps1 -Output "$stage/Compact.exe" -Test
if ($LASTEXITCODE) { throw 'Build or tests failed' }
$exe = "$stage/Compact.exe"
if ($sign) {
    Set-AuthenticodeSignature -FilePath $exe -Certificate $cert -HashAlgorithm SHA256 -TimestampServer $TimestampServer.AbsoluteUri | Out-Null
    $sig = Get-AuthenticodeSignature $exe
    if ($sig.Status -ne 'Valid' -or !$sig.TimeStamperCertificate -or $sig.SignerCertificate.Thumbprint -ne $Thumbprint) {
        throw 'Release signature or timestamp could not be verified.'
    }
}
Copy-Item LICENSE "$stage/LICENSE.txt" -Force
$readme = Get-Content CLIENT-README.txt -Raw
if (!$sign) {
    Write-Warning 'Unsigned alpha. Do not distribute a quarantined build.'
    $readme = "Unsigned alpha. No publisher signature is present." + [Environment]::NewLine + $readme
}
Set-Content "$stage/README.txt" $readme -Encoding UTF8 -NoNewline
$name = "compact-spectrum-$version-alpha-windows-x64.zip"
$zip = "$stage/$name"
Compress-Archive -LiteralPath "$stage/Compact.exe", "$stage/LICENSE.txt", "$stage/README.txt" -DestinationPath $zip -Force
Expand-Archive -LiteralPath $zip -DestinationPath "$stage/check"
if ((Get-FileHash $exe).Hash -ne (Get-FileHash "$stage/check/Compact.exe").Hash) {
    throw 'Archived executable differs from the verified build.'
}
$info = (Get-Item "$stage/check/Compact.exe").VersionInfo
$expected = @{
    CompanyName = 'rashi-7623'
    ProductName = 'Compact Spectrum'
    FileDescription = 'Compact Spectrum audio visualizer'
    InternalName = 'Compact'
    OriginalFilename = 'Compact.exe'
    FileVersion = $version
    ProductVersion = $version
}
foreach ($field in $expected.Keys) {
    if ($info.$field -cne $expected[$field]) { throw "Invalid VERSIONINFO field: $field" }
}
$hash = (Get-FileHash -Algorithm SHA256 $zip).Hash.ToLowerInvariant()
"$hash  $name" | Set-Content "$stage/SHA256SUMS.txt" -Encoding ASCII
$destination = if ($TestOnly) { 'native/test-packages' } else { 'native/dist' }
$out = Join-Path $destination (Split-Path $stage -Leaf)
New-Item -ItemType Directory -Force $out | Out-Null
Copy-Item -LiteralPath $zip, "$stage/SHA256SUMS.txt" -Destination $out
Write-Output (Resolve-Path $out).Path
