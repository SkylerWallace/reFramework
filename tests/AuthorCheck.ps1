[CmdletBinding()]
param([Parameter(Mandatory)] [string] $Directory)
$ErrorActionPreference='Stop'
Set-StrictMode -Version Latest
$root=Split-Path $PSScriptRoot -Parent
$work=(New-Item -ItemType Directory -Path $Directory).FullName
$kit="$work\Author Kit"
$zip="$work\AuthorKit.zip"
$null=& "$root\tools\Build-AuthorKit.ps1" -OutputFile $zip
[IO.Compression.ZipFile]::ExtractToDirectory($zip,$kit)
if (!(Test-Path -LiteralPath "$kit\docs\ReunionClients.md")) { throw "Missing legacy Blueprint guide" }
foreach ($doc in 'sdk\SettingsPage.h','sdk\DualMode.h','docs\NativeIcons.md','docs\NativeIcons.json','docs\IconBrowser.html','docs\Porting.md','examples\SettingControls\reFramework.json','examples\RFSettings\reFramework.json','examples\OptionalClient\OptionalClient.cpp') {
    if (!(Test-Path -LiteralPath "$kit\$doc" -PathType Leaf)) { throw "Missing porting resource $doc" }
}
$gallery=[IO.File]::ReadAllText("$kit\docs\IconBrowser.html")
if (!$gallery.Contains("const sheet=''") -or $gallery.Contains('iVBORw0KGgo') -or
    [regex]::Matches($gallery,'"key": "native:').Count -ne 1192) {
    throw 'Unexpected bundled artwork or missing icon keys'
}
$checker="$kit\reFrameworkCheck.exe"
$new="$kit\tools\New-Mod.ps1"
$env:LOCALAPPDATA="$work\Unused"
function Expect-Result([string[]] $Inputs,[int] $Code=0,[string] $Contains='') {
    # Windows PowerShell wraps redirected stderr in nonterminating errors.
    $ErrorActionPreference='Continue'
    # Keep diagnostic text intact even when a long fixture path fills the console width.
    $actual=(& $checker @Inputs 2>&1 | Out-String -Width 4096)
    if ($LASTEXITCODE -ne $Code -or !$actual.Contains($Contains)) {
        throw "Unexpected checker result $LASTEXITCODE for $Inputs, expected $Code $Contains. $actual"
    }
}
function Write-Fixture([string] $Path,[string] $Text) {
    [IO.File]::WriteAllText($Path,$Text)
}
$examples=Get-ChildItem "$root\examples" -Recurse -File | Where-Object Name -Match '(^|\.)reFramework\.json$|^settings\.json$'
Expect-Result $examples.FullName 0 'RF_ApplySettings'
$shipped=Get-ChildItem "$kit\examples" -Recurse -File | Where-Object Name -Match '(^|\.)reFramework\.json$|^settings\.json$'
Expect-Result $shipped.FullName 0 'RF_ApplySettings'
Expect-Result @('--help') 0 'Usage'
foreach ($kind in 'Settings','Ini','Json','Native','Blueprint','Archive') {
    $dir="$work\$kind"
    $null=& $new -Template $kind -Id "test.$kind" -Name "Test $kind" -Destination $dir
    Expect-Result @($dir) 0 "test.$($kind.ToLowerInvariant())"
    if ($kind -in 'Native','Blueprint','Archive') { Expect-Result @('--package',$dir) 1 }
}
if (!(Select-String -LiteralPath "$work\Native\LiveClient.cpp" -SimpleMatch 'RF_PLUGIN("test.native"' -Quiet)) {
    throw 'Native starter ID mismatch'
}
$null=& $new -Pak 'Name_P.pak' -Name 'Display Name' -Destination "$work\Files"
$sidecar="$work\Files\Name_P.reFramework.json"
Expect-Result @('--package',$sidecar) 1 'Name_P.pak'
Write-Fixture "$work\Files\Name_P.pak" 'inert'
Expect-Result @('--package',$sidecar)
Write-Fixture "$work\Files\Name_P.utoc" 'inert'
Expect-Result @('--package',$sidecar) 1 '.ucas'
Write-Fixture "$work\Files\Name_P.ucas" 'inert'
Expect-Result @('--package',$sidecar)
Write-Fixture $sidecar '{"icon":"native:U_MoogleCapture_Icon_MoogleYellowSurprised"}'
Expect-Result @($sidecar)
Write-Fixture $sidecar '{"icon":"native:MissingSprite"}'
Expect-Result @($sidecar) 1 'unknown native icon'
Write-Fixture $sidecar '{"settings":[]}'
Expect-Result @($sidecar) 1 'metadata'

$null=New-Item -ItemType Directory "$work\Dual"
Write-Fixture "$work\Dual\D3DCompiler_43.dll" 'inert'
$dual='{"schema":2,"name":"Dual","id":"test.dual","management":{"type":"native","adapter":"dualMode","phase":"preMount","binary":"D3DCompiler_43.dll"}}'
Write-Fixture "$work\Dual\reFramework.json" $dual
Expect-Result @('--package',"$work\Dual")
Write-Fixture "$work\Dual\reFramework.json" ($dual.Replace('"binary":','"autoStart":true,"binary":'))
Expect-Result @('--package',"$work\Dual")
Write-Fixture "$work\Dual\reFramework.json" ($dual.Replace('"binary":','"autoStart":"yes","binary":'))
Expect-Result @('--package',"$work\Dual") 1
foreach ($bad in '../test.dll','sub/test.dll','C:test.dll','CON.dll','other.asi','bad..dll') {
    Write-Fixture "$work\Dual\reFramework.json" ($dual.Replace('D3DCompiler_43.dll',$bad))
    Expect-Result @('--package',"$work\Dual") 1
}
Write-Fixture "$work\Native\reFrameworkPlugin.dll" 'inert'
Expect-Result @('--package',"$work\Native")
Write-Fixture "$work\Native\reFramework.state.json" '{}'
Expect-Result @('--package',"$work\Native") 1 'player state'
$null=New-Item -ItemType Directory "$work\Archive\Packages","$work\Blueprint\Content\Paks\WindowsNoEditor"
Write-Fixture "$work\Archive\Packages\a.pak" 'inert'
Expect-Result @('--package',"$work\Archive")
Write-Fixture "$work\Blueprint\Blueprint.uplugin" '{}'
foreach ($ext in 'pak','utoc','ucas') { Write-Fixture "$work\Blueprint\Content\Paks\WindowsNoEditor\a.$ext" 'inert' }
Expect-Result @('--package',"$work\Blueprint") 0 'ShowHints  Boolean'
Expect-Result @("$work\Settings","$work\Settings") 1 'duplicate mod ID'
$ini="$work\Ini\Camera.ini"
Write-Fixture $ini "[Camera]$([Environment]::NewLine)zoom=20"
Expect-Result @("$work\Ini") 1 'Camera.ini'
Write-Fixture $ini "[Camera]$([Environment]::NewLine)zoom=6"
$before=[Convert]::ToBase64String([IO.File]::ReadAllBytes($ini))
Expect-Result @('--package',"$work\Ini")
$refused=$false
try { $null=& $new -Template Ini -Id 'other' -Name 'Other' -Destination "$work\Ini" } catch { $refused=$true }
if (!$refused -or [Convert]::ToBase64String([IO.File]::ReadAllBytes($ini)) -ne $before) { throw 'Unexpected template overwrite' }
Expect-Result @("$work\Ini") 0 'test.ini'
$manifest="$work\Settings\reFramework.json"
foreach ($bad in '{"id":"a","settings":[{"id":"k","default":0,"min":1,"max":2}]}',
                 '{"id":"a","settings":[{"id":"k","default":true,"aply":"live"}]}',
                 '{"id":"a","settings":[{"id":"k","default":true},{"id":"k","default":false}]}',
                 '{"id":"a","config":{"file":"../a.json"},"settings":[{"id":"k","default":true}]}') {
    Write-Fixture $manifest $bad
    Expect-Result @($manifest) 1 'settings['
}
Write-Fixture $manifest 'bad'
Expect-Result @($manifest) 1 'manifest'
if (Test-Path "$env:LOCALAPPDATA\reFramework") { throw 'Player settings accessed' }
Write-Output 'Author kit, all examples, seven starters, diagnostics, and package checks passed'
