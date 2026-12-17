# Manage only the matched loader set. The ZIP is supplied by the player.
# Never extract mod examples, user settings, or arbitrary archive paths.
[CmdletBinding(DefaultParameterSetName='Install')]
param(
    [Parameter(Mandatory)][string]$GameRoot,
    [Parameter(Mandatory,ParameterSetName='Install')][string]$Package,
    [Parameter(ParameterSetName='Install')]
    [Parameter(Mandatory,ParameterSetName='Remove')][string]$InstalledPackage,
    [Parameter(Mandatory,ParameterSetName='Remove')][switch]$Remove,
    [Parameter(Mandatory,ParameterSetName='Undo')][ValidatePattern('^[a-f0-9]{32}$')][string]$Rollback
)
Set-StrictMode -Version Latest
$ErrorActionPreference = 'Stop'
Add-Type -AssemblyName System.IO.Compression.FileSystem

function Assert-PlainPath([string]$Path, [bool]$Directory) {
    $item = Get-Item -LiteralPath $Path -Force
    if ($item.PSIsContainer -ne $Directory -or ($item.Attributes -band [IO.FileAttributes]::ReparsePoint)) {
        throw "Unexpected file type or link at $Path"
    }
}

function Get-Digest([string]$Path) {
    if (!(Test-Path -LiteralPath $Path)) { return '-' }
    Assert-PlainPath $Path $false
    return (Get-FileHash -LiteralPath $Path -Algorithm SHA256).Hash
}

# Read the root layout for standalone, Win64 for external and paired.
# Reject ambiguous aliases before writing anything into the game.
function Read-Package([string]$ZipPath, [string]$Destination) {
    $hashes = @{}
    if (!$ZipPath) { return $hashes }
    $zip = [IO.Compression.ZipFile]::OpenRead((Get-Item -LiteralPath $ZipPath).FullName)
    try {
        $prefix = if ($zip.GetEntry('End/Binaries/Win64/D3DCompiler_43.dll')) { 'End/Binaries/Win64/' }
                  elseif ($zip.GetEntry('Win64/D3DCompiler_43.dll')) { 'Win64/' } else { '' }
        foreach ($name in $files) {
            $entries = @($zip.Entries | Where-Object { $_.FullName -in @($name,"Win64/$name","End/Binaries/Win64/$name") })
            if (!$entries.Count -and $name -eq 'reFramework.dll') { continue }
            if (!$entries.Count -and $name -eq 'reFrameworkHost.exe' -and
                $prefix -eq 'End/Binaries/Win64/' -and !$hashes.ContainsKey('reFramework.dll') -and
                $zip.GetEntry($prefix + 'ThirdPartyNotices.txt')) { continue }
            if ($entries.Count -ne 1 -or $entries[0].FullName -cne "$prefix$name" -or
                $entries[0].Length -lt 1 -or $entries[0].Length -gt 64MB) { throw "Missing or ambiguous $name" }
            $stream = $entries[0].Open()
            try { $hashes[$name] = (Get-FileHash -InputStream $stream -Algorithm SHA256).Hash }
            finally { $stream.Dispose() }
            if ($Destination) {
                $to = Join-Path $Destination $name
                [IO.Compression.ZipFileExtensions]::ExtractToFile($entries[0],$to)
                if ((Get-Digest $to) -ne $hashes[$name]) { throw "Staging failed for $name" }
            }
        }
    } finally { $zip.Dispose() }
    return $hashes
}

# Match Archives.cpp's RF1 manifest. Only inspect direct children. Archive
# files may be hardlinks to an external library, so never edit their bytes.
function Get-DeploymentDigest([string]$Directory) {
    if (!(Test-Path -LiteralPath $Directory)) { return '-' }
    Assert-PlainPath $Directory $true
    $receipt = Join-Path $Directory 'deployment.txt'
    $hash = Get-Digest $receipt
    if ($hash -eq '-' -or (Get-Item -LiteralPath $receipt).Length -gt 8MB) { throw 'Missing or invalid deployment receipt' }
    $lines = [IO.File]::ReadAllLines($receipt)
    if (!$lines.Length -or $lines[0] -cnotmatch '^RF1 ([0-9]+)$') { throw 'Unknown deployment format' }
    $count = [int]$Matches[1]
    if ($count -gt 4096 -or $lines.Length -le $count) { throw 'Incomplete deployment receipt' }
    for ($i=1; $i -le $count; ++$i) {
        if ($lines[$i] -notmatch '^\S+ -?[0-9]+ -?[0-9]+$') { throw 'Invalid deployment record' }
    }
    $expected = @{}
    for ($i=$count+1; $i -lt $lines.Length; ++$i) {
        if ($lines[$i] -notmatch '^("[a-z0-9_. -]+"|[a-z0-9_.-]+) ([a-f0-9]{64})$') { throw 'Invalid archive record' }
        $name = $Matches[1].Trim('"')
        $digest = $Matches[2]
        # Deployment::Write also records a single hashed Data Object merge report.
        if ($expected.ContainsKey($name) -or
            ($name -cne 'merged.txt' -and $name -notmatch '\.(pak|ucas|utoc)$')) {
            throw 'Unexpected archive name'
        }
        $expected[$name] = $digest
    }
    foreach ($file in Get-ChildItem -LiteralPath $Directory -Force) {
        if ($file.Name -eq 'deployment.txt') { continue }
        if (!$expected.ContainsKey($file.Name) -or (Get-Digest $file.FullName) -ne $expected[$file.Name]) {
            throw "Unrecognized or changed archive $($file.Name)"
        }
        $expected.Remove($file.Name)
    }
    if ($expected.Count) { throw 'Incomplete deployment' }
    return $hash
}

function Assert-GameClosed {
    if (Get-Process -Name 'ff7rebirth','ff7rebirth_','reFrameworkHost','reFrameworkUpdater' -ErrorAction SilentlyContinue) {
        throw 'Close Rebirth and wait for its deployment host to exit first.'
    }
}

$root = (Get-Item -LiteralPath $GameRoot -Force).FullName
$end = Join-Path $root End
$bin = Join-Path $end 'Binaries\Win64'
$paks = Join-Path $end 'Content\Paks'
$deployed = Join-Path $paks '~reFramework'
$history = Join-Path $end 'reFramework-recovery'
$files = @('D3DCompiler_43.dll','reFramework.dll','reFrameworkHost.exe')
Assert-GameClosed
foreach ($folder in @($root,$end,"$end\Binaries",$bin,"$end\Content",$paks)) { Assert-PlainPath $folder $true }
Assert-PlainPath "$bin\ff7rebirth_.exe" $false
if (!(Test-Path -LiteralPath $history)) { [void][IO.Directory]::CreateDirectory($history) }
Assert-PlainPath $history $true
$id = if ($Rollback) { $Rollback } else { [guid]::NewGuid().ToString('N') }
$work = Join-Path $history $id
$before = Join-Path $work 'before'
$staged = Join-Path $work 'staged'
$parked = Join-Path $work 'deployment'
$journal = Join-Path $work 'transaction.json'

# Accept the before, after, and mid-swap states only. Check every path
# before moving the first file. The proxy always returns last.
function Undo-Install {
    Assert-GameClosed
    foreach ($d in @($work,$before,$staged)) { Assert-PlainPath $d $true }
    Assert-PlainPath $journal $false
    if (Test-Path -LiteralPath "$work\restored") { throw 'Already restored' }
    $plan = [IO.File]::ReadAllText($journal) | ConvertFrom-Json
    if ($plan.id -ne $id -or $plan.root -ne $root) { throw 'Recovery record mismatch' }
    foreach ($name in $files) {
        $old = $plan.old.$name
        $new = $plan.new.$name
        $current = Get-Digest "$bin\$name"
        $saved = Get-Digest "$before\$name"
        if ($old -notmatch '^(-|[a-f0-9]{64})$' -or $new -notmatch '^(-|[a-f0-9]{64})$' -or
            !(($saved -eq '-' -and $current -eq $old) -or
              ($saved -eq $old -and $current -in @('-',$new)))) {
            throw "Refusing to replace changed file $name"
        }
        if ($current -ne '-' -and ($saved -ne '-' -or $old -eq '-') -and
            (Test-Path -LiteralPath "$staged\$name")) { throw 'Unexpected staging file' }
    }
    # Undoing a first install removes the only loader. A later deployment
    # must go through Remove so it is verified and parked with the loaders.
    if ($plan.old.'D3DCompiler_43.dll' -eq '-' -and (Test-Path -LiteralPath $deployed)) {
        $initial = $plan.PSObject.Properties['initialDeployment']
        if (!$initial -or $initial.Value -eq '-' -or (Get-DeploymentDigest $deployed) -ne $initial.Value) {
            throw 'Deployment present. Use -Remove with the exact -InstalledPackage ZIP to remove it with the loaders.'
        }
    }
    if ($plan.archives -ne '-') {
        $active = Get-DeploymentDigest $deployed
        $backup = Get-DeploymentDigest $parked
        if (!(($active -eq '-' -and $backup -eq $plan.archives) -or
              ($backup -eq '-' -and $active -eq $plan.archives))) { throw 'Deployment changed' }
    }
    foreach ($name in $files) {
        if ((Test-Path -LiteralPath "$bin\$name") -and
            ((Test-Path -LiteralPath "$before\$name") -or $plan.old.$name -eq '-')) {
            [IO.File]::Move("$bin\$name","$staged\$name")
        }
    }
    if ($plan.archives -ne '-' -and (Test-Path -LiteralPath $parked)) { [IO.Directory]::Move($parked,$deployed) }
    foreach ($name in $installOrder) {
        if (Test-Path -LiteralPath "$before\$name") { [IO.File]::Move("$before\$name","$bin\$name") }
        if ((Get-Digest "$bin\$name") -ne $plan.old.$name) { throw "Failed to restore $name" }
    }
    [IO.File]::WriteAllText("$work\restored",$id)
    "Restored $id"
}

$installOrder = @('reFrameworkHost.exe','reFramework.dll','D3DCompiler_43.dll')
if ($Rollback) { Undo-Install; return }

$oldFiles = Read-Package $InstalledPackage ''
foreach ($name in $files) {
    if (!$oldFiles.ContainsKey($name)) { $oldFiles[$name] = '-' }
    if ((Get-Digest "$bin\$name") -ne $oldFiles[$name]) {
        throw "Unexpected $name. Supply the exact -InstalledPackage ZIP or resolve the loader conflict."
    }
}
$initialDeployment = if (!$InstalledPackage) { Get-DeploymentDigest $deployed } else { '-' }
[void][IO.Directory]::CreateDirectory($before)
[void][IO.Directory]::CreateDirectory($staged)
$newFiles = Read-Package $Package $staged
# Retire only a verified legacy deployment when switching to direct mounts.
$archives = if ($Remove -or !$newFiles.ContainsKey('reFrameworkHost.exe')) { Get-DeploymentDigest $deployed } else { '-' }
foreach ($name in $files) { if (!$newFiles.ContainsKey($name)) { $newFiles[$name] = '-' } }
$plan = @{id=$id; root=$root; old=$oldFiles; new=$newFiles; archives=$archives; initialDeployment=$initialDeployment}
[IO.File]::WriteAllText($journal,($plan | ConvertTo-Json -Depth 4))
"Recovery ID $id"
Assert-GameClosed
try {
    foreach ($name in $files) {
        if ((Get-Digest "$bin\$name") -ne $oldFiles[$name]) { throw "File changed during preparation: $name" }
        if ($oldFiles[$name] -ne '-') { [IO.File]::Move("$bin\$name","$before\$name") }
    }
    if ($archives -ne '-') { [IO.Directory]::Move($deployed,$parked) }
    foreach ($name in $installOrder) {
        if ($newFiles[$name] -ne '-') { [IO.File]::Move("$staged\$name","$bin\$name") }
        if ((Get-Digest "$bin\$name") -ne $newFiles[$name]) { throw "Failed to install $name" }
    }
} catch {
    $failure = $_
    Undo-Install
    throw $failure
}
"Completed $($PSCmdlet.ParameterSetName)"
