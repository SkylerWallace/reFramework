[CmdletBinding()]
param([Parameter(Mandatory)] [string] $OutputFile)
$ErrorActionPreference='Stop'
Set-StrictMode -Version Latest
Add-Type -AssemblyName System.IO.Compression
Add-Type -AssemblyName System.IO.Compression.FileSystem
$root=Split-Path $PSScriptRoot -Parent
# Ship a fixed selection. Never include local player files, compiled mods, or lab state.
$entries=[ordered]@{
    'README.md'='AuthorGuide.md'
    'ThirdPartyNotices.txt'='ThirdPartyNotices.txt'
    'third_party/puff/README.md'='third_party/puff/README.md'
    'third_party/puff/puff.h'='third_party/puff/puff.h'
    'tools/LegacyProvider/README.md'='tools/LegacyProvider/README.md'
    'tools/check_blueprint_provider.py'='tools/check_blueprint_provider.py'
    'examples/SampleMod/settings.json'='examples/SampleMod/settings.json'
    'docs/NativeIcons.md'='docs/NativeIcons.md'
    'docs/NativeIcons.json'='docs/NativeIcons.json'
    'docs/IconBrowser.html'='docs/IconBrowser.html'
    'reFrameworkCheck.exe'='build/reFrameworkCheck.exe'
    'tools/New-Mod.ps1'='tools/New-Mod.ps1'
    'examples/ArchiveMetadata/TravelOutfit_P.reFramework.json'='examples/ArchiveMetadata/TravelOutfit_P.reFramework.json'
}
foreach ($name in 'QuickCamera','QuickHUD','Palette','LiveClient','OptionalClient','RFSettings','SettingControls') {
    $file="examples/$name/reFramework.json"
    $entries[$file]=$file
}
foreach ($name in 'ArchiveObserver','Pulse','SharedLists') {
    $entries["examples/$name/$name.cpp"]="examples/$name/$name.cpp"
    $entries["examples/$name/reFramework.json"]="examples/$name/reFramework.json"
}
foreach ($file in 'examples/QuickCamera/Camera.ini','examples/QuickHUD/HUD.json',
         'examples/LiveClient/LiveClient.cpp','examples/OptionalClient/OptionalClient.cpp') {
    $entries[$file]=$file
}
foreach ($name in 'reFramework.hpp','reFramework.h','SettingsPage.h','DualMode.h','Plugin.h','Archives.h','ArchiveCore.hpp',
         'BlueprintConfig.h','Catalog.h','NativeUI.h','NativeUI.hpp','SharedLists.h') {
    $entries["sdk/$name"]="sdk/$name"
}
foreach ($name in 'Porting','Declarative','BlueprintConfig','Blueprints','CppSDK','Management','AutomaticArchives',
         'Registry','Profiles','NativeUI','Compatibility','LegacyDiscovery','ReunionClients','PartyPreview','ExternalLibrary','Archives',
         'BlueprintContracts','CookedMerge','SampleMod','retroFITS') {
    $entries["docs/$name.md"]="docs/$name.md"
}
foreach ($entry in $entries.Values) {
    $file=Get-Item -LiteralPath (Join-Path $root $entry)
    if ($file.PSIsContainer -or ($file.Attributes -band [IO.FileAttributes]::ReparsePoint)) { throw "Unexpected input $entry" }
}
# The local preview renderer can embed an atlas. Ship only the catalog.
$catalog=[IO.File]::ReadAllText((Join-Path $root 'docs/IconBrowser.html'))
if (!$catalog.Contains("const sheet='';") -or $catalog.Contains('iVBORw0KGgo')) {
    throw 'Generate the metadata-only catalog with python -B tools/icon_catalog.py'
}
$target=$ExecutionContext.SessionState.Path.GetUnresolvedProviderPathFromPSPath($OutputFile)
$zip=[IO.Compression.ZipFile]::Open($target,[IO.Compression.ZipArchiveMode]::Create)
try {
    foreach ($entry in $entries.GetEnumerator()) {
        $null=[IO.Compression.ZipFileExtensions]::CreateEntryFromFile($zip,(Join-Path $root $entry.Value),$entry.Key)
    }
} finally { $zip.Dispose() }
Get-Item -LiteralPath $target
