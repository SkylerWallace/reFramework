# Generate starter files only. Never copy a seed config over a player's file.
[CmdletBinding(DefaultParameterSetName='Manifest')]
param(
    [Parameter(Mandatory,ParameterSetName='Manifest')]
    [ValidateSet('Settings','Ini','Json','Native','Blueprint','Archive')]
    [string] $Template,

    [Parameter(Mandatory,ParameterSetName='Manifest')]
    [ValidatePattern('^[A-Za-z0-9_-][A-Za-z0-9_.-]{0,63}$')]
    [string] $Id,

    [Parameter(Mandatory,ParameterSetName='Sidecar')]
    [string] $Pak,

    [Parameter(Mandatory)] [ValidateLength(1,28)] [string] $Name,
    [Parameter(Mandatory)] [string] $Destination
)
$ErrorActionPreference='Stop'
Set-StrictMode -Version Latest
$examples=Join-Path (Split-Path $PSScriptRoot -Parent) 'examples'
$dir=$ExecutionContext.SessionState.Path.GetUnresolvedProviderPathFromPSPath($Destination)
if ($Name -match '[\x00-\x1f<]|^\$' -or !$Name.Trim()) { throw 'Choose a plain display name.' }
for ($parent=[IO.DirectoryInfo]::new($dir); $null -ne $parent; $parent=$parent.Parent) {
    if ($parent.Exists -and ($parent.Attributes -band [IO.FileAttributes]::ReparsePoint)) {
        throw "Choose a destination without links. Found $parent"
    }
}
$utf8=[Text.UTF8Encoding]::new($false)
$files=[ordered]@{}
if ($PSCmdlet.ParameterSetName -eq 'Sidecar') {
    if ($Pak -ne [IO.Path]::GetFileName($Pak) -or $Pak -notmatch '^.+\.pak$' -or
        $Pak.IndexOfAny([IO.Path]::GetInvalidFileNameChars()) -ge 0 -or
        $Pak -match '^(con|prn|aux|nul|com\d|lpt\d)(\.| )') { throw 'Supply the PAK filename only.' }
    $files[[IO.Path]::ChangeExtension($Pak,'reFramework.json')]=@{name=$Name} | ConvertTo-Json
} else {
    $Id=$Id.ToLowerInvariant()
    $source=@{Ini='QuickCamera';Json='QuickHUD';Native='LiveClient';Blueprint='RFSettings'}
    if ($source.ContainsKey($Template)) {
        $base=Join-Path $examples $source[$Template]
        $manifest=Get-Content -Raw -LiteralPath "$base\reFramework.json" -Encoding UTF8 | ConvertFrom-Json
        if ($Template -eq 'Native') {
            $files['LiveClient.cpp']=[IO.File]::ReadAllText("$base\LiveClient.cpp").Replace('example.live',$Id)
        }
        if ($Template -eq 'Json') {
            # Existing mods should opt in only when they support live reload.
            foreach ($setting in $manifest.settings) { $setting.PSObject.Properties.Remove('apply') }
        }
    } elseif ($Template -eq 'Archive') {
        $manifest=[pscustomobject]@{management=@{type='archive'}}
    } else {
        $manifest=[pscustomobject]@{settings=@(@{id='showHints';default=$true})}
    }
    $manifest | Add-Member -Force -NotePropertyMembers ([ordered]@{
        id=$Id; name=$Name; description="Settings for $Name."
    })
    $files['reFramework.json']=$manifest | ConvertTo-Json -Depth 12
}
foreach ($file in $files.Keys) {
    if (Test-Path -LiteralPath (Join-Path $dir $file)) { throw "Would overwrite $file" }
}
$null=[IO.Directory]::CreateDirectory($dir)
foreach ($file in $files.Keys) {
    $path=Join-Path $dir $file
    $stream=[IO.File]::Open($path,[IO.FileMode]::CreateNew,[IO.FileAccess]::Write)
    try {
        $bytes=$utf8.GetBytes($files[$file])
        $stream.Write($bytes,0,$bytes.Length)
    } finally { $stream.Dispose() }
    Write-Output $path
}
