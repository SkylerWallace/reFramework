# Build.cmd runs this from build, before resource compilation and after linking.
param([string]$Verify)
$ErrorActionPreference = 'Stop'
$version = $env:RF_FILE_VERSION
if (!$version) { $version = '1.1.1-dev' }
if ($version -cnotmatch '^([0-9]+\.[0-9]+\.[0-9]+)(-[A-Za-z0-9]+(\.[A-Za-z0-9]+)*)?\z') {
    throw "Invalid file version: $version"
}
# Windows stores four unsigned 16-bit fields. Preserve the full label in Details.
$numbers = [uint16[]]($Matches[1].Split('.') + '0')
$prerelease = $version.Contains('-')
if ($Verify) {
    $info = (Get-Item -LiteralPath $Verify).VersionInfo
    $description = switch ([IO.Path]::GetFileName($Verify)) {
        'D3DCompiler_43.dll' { 'Mod manager and native UI framework for FINAL FANTASY VII REBIRTH' }
        'reFrameworkHost.exe' { 'Mod deployment and update companion for FINAL FANTASY VII REBIRTH' }
        'reFrameworkUpdater.exe' { 'Optional reFramework updater for FINAL FANTASY VII REBIRTH' }
        'reFrameworkCheck.exe' { 'Mod validation tool for FINAL FANTASY VII REBIRTH' }
        default { throw "Unexpected binary $Verify" }
    }
    $fixed = $info.FileMajorPart, $info.FileMinorPart, $info.FileBuildPart, $info.FilePrivatePart
    if ($info.ProductName -cne 'reFramework' -or
        $info.OriginalFilename -cne [IO.Path]::GetFileName($Verify) -or
        $info.FileDescription -cne $description -or
        $info.FileVersion -cne $version -or $info.ProductVersion -cne $version -or
        ($fixed -join '.') -ne ($numbers -join '.') -or $info.IsPreRelease -ne $prerelease) {
        throw "Incorrect version resource in $Verify (expected $version)"
    }
    Write-Output "Verified $Verify metadata ($version)"
    return
}
$flags = if ($prerelease) { 'VS_FF_PRERELEASE' } else { '0' }
@"
#define RF_VERSION_NUMBERS $($numbers -join ',')
#define RF_VERSION_TEXT "$version"
#define RF_VERSION_FLAGS $flags
"@ | Set-Content -Encoding Ascii -LiteralPath DllVersion.h
