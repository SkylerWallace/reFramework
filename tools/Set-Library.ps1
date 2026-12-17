# Run once with Rebirth closed. This creates only the pointer file. Existing
# packages, profiles, Vortex settings, and the game executables stay untouched.
[CmdletBinding()]
param(
    [Parameter(Mandatory)][string]$Win64,
    [Parameter(Mandatory)][string]$Library
)
$ErrorActionPreference = 'Stop'

function Get-PlainDirectory([string]$Path) {
    $folder = Get-Item -LiteralPath $Path -Force
    if (-not ($folder -is [IO.DirectoryInfo]) -or $folder.FullName -notmatch '^[A-Za-z]:\\') {
        throw "Expected a local directory. Check $Path"
    }
    for ($parent = $folder; $parent; $parent = $parent.Parent) {
        if ($parent.Attributes -band [IO.FileAttributes]::ReparsePoint) {
            throw "Choose a directory without links. Check $($parent.FullName)"
        }
    }
    return $folder
}

$bin = Get-PlainDirectory $Win64
$root = Get-PlainDirectory $Library
$null = Get-PlainDirectory (Join-Path $root.FullName 'Mods')
if ($bin.Name -ne 'Win64' -or $bin.Parent.Name -ne 'Binaries' -or $bin.Parent.Parent.Name -ne 'End' -or
    !(Test-Path -LiteralPath (Join-Path $bin.FullName 'ff7rebirth_.exe') -PathType Leaf)) {
    throw 'Choose the End\Binaries\Win64 directory containing ff7rebirth_.exe.'
}
$game = $bin.Parent.Parent.Parent.FullName.TrimEnd('\') + '\'
$outside = $root.FullName.TrimEnd('\') + '\'
if ($game.StartsWith($outside, [StringComparison]::OrdinalIgnoreCase) -or
    $outside.StartsWith($game, [StringComparison]::OrdinalIgnoreCase)) {
    throw 'Use separate directories for the game and library.'
}
if (Get-Process -Name 'ff7rebirth*' -ErrorAction SilentlyContinue) {
    throw 'Close Rebirth before configuring its library.'
}
$pointer = Join-Path $bin.FullName 'reFramework.library.txt'
$bytes = [Text.Encoding]::UTF8.GetBytes($root.FullName)
$stream = [IO.File]::Open($pointer, [IO.FileMode]::CreateNew, [IO.FileAccess]::Write, [IO.FileShare]::None)
try {
    $stream.Write($bytes, 0, $bytes.Length)
} finally {
    $stream.Dispose()
}
Write-Output "Created the Default profile seed at $pointer for $($root.FullName). Existing profile lists take precedence."
