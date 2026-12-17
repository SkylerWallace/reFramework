# Integration check only. The mod owns its build, SDK snapshot, and package.
param([Parameter(Mandatory)][string] $RetroFits)
$ErrorActionPreference = 'Stop'
$project = (Resolve-Path "$PSScriptRoot\..\..").Path
$fits = (Resolve-Path $RetroFits).Path
foreach ($name in 'Archives.h','SettingsPage.h','DualMode.h','RetroFitsPair.h') {
    $client=Get-Content -LiteralPath "$fits\src\third_party\reFramework\$name"
    $hostHeader=Get-Content -LiteralPath "$project\sdk\$name"
    if (Compare-Object $client $hostHeader -CaseSensitive -SyncWindow 0) { throw "SDK mismatch in $name" }
}
& "$fits\Build.cmd"
if ($LASTEXITCODE) { throw 'retroFITS build failed' }
& "$fits\tests\Preferences.cmd"
if ($LASTEXITCODE) { throw 'Preference tests failed' }
& "$fits\tools\PackageDual.ps1"
& "$PSScriptRoot\PackageModern.ps1" -RetroFits $fits
