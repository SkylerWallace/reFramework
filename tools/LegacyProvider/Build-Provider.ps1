# Invoked from a disposable copy of a matching End editor project. Deliberately
# excludes previously installed content, Mods, generated files, and game saves.
[CmdletBinding()]
param(
    [Parameter(Mandatory)] [string] $Engine,
    [Parameter(Mandatory)] [string] $Template,
    [Parameter(Mandatory)] [string] $Destination,
    [ValidateSet('RFEvents', 'RFSettings', 'FF7RML')] [string] $Package = 'RFEvents',
    [string] $VcVars
)
$ErrorActionPreference = 'Stop'
Set-StrictMode -Version Latest
$Engine = (Resolve-Path -LiteralPath $Engine).Path
$Template = (Resolve-Path -LiteralPath $Template).Path
$Project = [IO.Path]::GetFullPath($Destination)
if (Test-Path -LiteralPath $Project) { throw 'Use a new, empty destination path.' }
if ($Project.StartsWith($Template + '\', [StringComparison]::OrdinalIgnoreCase)) {
    throw 'The destination cannot be a child of the template.'
}
$Editor = Join-Path $Engine 'Binaries\Win64\UE4Editor-Cmd.exe'
$Uat = Join-Path $Engine 'Build\BatchFiles\RunUAT.bat'
$Descriptor = Join-Path $Project 'End.uproject'
$Author = Join-Path $Project 'Plugins\RFProviderEditor'
$Mod = Join-Path $Project "Mods\$Package"
foreach ($Path in @($Editor, $Uat, "$Template\End.uproject")) {
    if (!(Test-Path -LiteralPath $Path -PathType Leaf)) { throw "Missing $Path" }
}
if (Get-ChildItem "$Template\Plugins" -Recurse -Filter FF7RML.uplugin) {
    throw 'The template already contains a legacy provider. Supply a clean editor project.'
}
$null = New-Item -ItemType Directory -Path "$Mod\Content", "$Project\Plugins", "$Project\Content"
foreach ($Name in 'End.uproject','Binaries','Build','Config','Source') {
    Copy-Item -LiteralPath "$Template\$Name" -Destination $Project -Recurse
}
Get-ChildItem "$Template\Plugins" -Directory | Where-Object Name -ne 'RFProviderEditor' |
    Copy-Item -Destination "$Project\Plugins" -Recurse
Copy-Item -LiteralPath "$PSScriptRoot\RFProviderEditor" -Destination $Author -Recurse
Copy-Item -LiteralPath "$PSScriptRoot\$Package.uplugin" -Destination $Mod
if ($VcVars) {
    & "$PSScriptRoot\Build-EditorModule.ps1" -Engine $Engine -Plugin $Author -VcVars $VcVars
} else {
    & "$Engine\Binaries\DotNET\UnrealBuildTool.exe" EndEditor Win64 Development "-Project=$Descriptor" -Module=RFProviderEditor -NoHotReload -NoEngineChanges -NoUBTMakefiles
    if ($LASTEXITCODE) { throw "UnrealBuildTool failed ($LASTEXITCODE)" }
}
$Switch = if ($Package -eq 'RFEvents') { '-RFBuildEvents' } elseif ($Package -eq 'RFSettings') { '-RFBuildSettings' } else { '-RFBuildProvider' }
$Arguments = @(
    ('"' + $Descriptor + '"'), '-ddc=NoShared', "-EnablePlugins=$Package,RFProviderEditor",
    '-run=pythonscript', $Switch, '-script=print(123)', '-unattended', '-nullrhi',
    '-NoShaderCompile', '-NoAssetRegistryCache', '-NoAsyncAssetRegistry', '-nosplash'
)
function Invoke-AuthoringStep($Program, $Arguments, $Label) {
    $Process = Start-Process -FilePath $Program -ArgumentList $Arguments -WindowStyle Hidden -Wait -PassThru -RedirectStandardOutput "$Project\$Label.log" -RedirectStandardError "$Project\$Label.err"
    if ($Process.ExitCode) { throw "$Label failed. See $Project\$Label.log and Saved\Logs\End.log" }
}
Invoke-AuthoringStep $Editor $Arguments 'Author'
$Expected = if ($Package -ne 'FF7RML') { 1 } else { 18 }
$Actual = @(Get-ChildItem -LiteralPath "$Mod\Content" -Recurse -Filter *.uasset).Count
if ($Actual -ne $Expected) { throw "Editor authored $Actual packages, expected $Expected" }
if ($Package -eq 'FF7RML') {
    $TestArgs = $Arguments -replace '^-RFBuildProvider$', '-RFTestProvider'
    Invoke-AuthoringStep $Editor $TestArgs 'Check'
    if (!(Select-String -LiteralPath "$Project\Saved\Logs\End.log" -SimpleMatch 'RFProvider: editor checks passed' -Quiet)) {
        throw 'Provider registration checks did not run successfully'
    }
}
$Cook = @(
    ('"-ScriptsForProject=' + $Descriptor + '"'), 'PackagePlugin', ('"-Project=' + $Descriptor + '"'),
    "-DLCName=$Package", '-clientconfig=Shipping', '-LaunchGame_WindowsNoEditor=None',
    '-nocompileeditor', '-installed', '-utf8output', '-AdditionalCookerOptions=-ddc=NoShared'
)
Invoke-AuthoringStep $Uat $Cook 'Cook'
Get-Item -LiteralPath "$Project\Saved\ArchivedPlugins\$Package\$Package-WindowsNoEditor.zip"

