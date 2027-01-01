# Read-only triage on the affected Windows device. Do not print user paths.
$ErrorActionPreference = 'Stop'
$status = Get-MpComputerStatus
$status | Select-Object AMEngineVersion, AntivirusSignatureVersion, AntivirusSignatureLastUpdated, RealTimeProtectionEnabled
$names = @{}
foreach ($item in Get-MpThreat) { $names[[string]$item.ThreatID] = $item.ThreatName }
$found = $false
foreach ($item in Get-MpThreatDetection) {
    $matchesApp = $item.Resources -match '(?i)compact-spectrum-[\w.-]+\.zip|[\\/]Compact\.exe\b'
    if (!$matchesApp) { continue }
    $found = $true
    [pscustomobject]@{
        Detected = $item.InitialDetectionTime
        ThreatID = $item.ThreatID
        Name = $names[[string]$item.ThreatID]
        ActionID = $item.ActionID
        ActionSucceeded = $item.ActionSuccess
        Archive = [bool]($matchesApp -match 'compact-spectrum-[\w.-]+\.zip')
    } | Format-List
}
if (!$found) { Write-Output 'No matching Defender history found. This is not a safety verdict.' }
