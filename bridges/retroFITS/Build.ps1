# Build a local interoperability fixture from the RebirthUI branch.
# The user's checkout, the standalone mod builds, and game are never edited.
[CmdletBinding()]
param([Parameter(Mandatory)][string] $RetroFits)
$ErrorActionPreference = 'Stop'
$project = (Resolve-Path "$PSScriptRoot\..\..").Path
$revision = 'c52c742f02f301824afb4d9071f5c6d4687ad530'
$work = Join-Path $project ('build\fits-' + [guid]::NewGuid().ToString('N'))
$null = New-Item -ItemType Directory -Path $work
git -C $RetroFits archive --format=zip -o "$work\source.zip" $revision
if ($LASTEXITCODE) { throw 'The pinned retroFITS rebirth-ui revision is unavailable' }
Expand-Archive -LiteralPath "$work\source.zip" -DestinationPath "$work\source"
$null = New-Item -ItemType Directory -Path "$work\source\build"
Copy-Item "$PSScriptRoot\Attach.cpp","$PSScriptRoot\Framework.def" "$work\source\build"
$build = Get-Content -Raw -LiteralPath "$work\source\Build.cmd"
$anchor = 'pushd "build" || exit /b 1'
if (!$build.Contains($anchor) -or !$build.Contains('/link bcrypt.lib')) { throw 'Unknown build recipe' }
$build = $build.Replace($anchor, @'
pushd "build" || exit /b 1
lib /nologo /machine:X64 /def:Framework.def /out:Framework.lib || exit /b 1
cl /nologo /std:c++17 /EHsc /O2 /MT /c Attach.cpp || exit /b 1
'@).Replace('/link bcrypt.lib', 'Attach.obj Framework.lib /link bcrypt.lib')
Set-Content -LiteralPath "$work\source\Combined.cmd" -Value $build -Encoding ascii
& "$work\source\Combined.cmd"
if ($LASTEXITCODE) { throw 'retroFITS bridge build failed' }
$out = Join-Path $work 'Win64'
$null = New-Item -ItemType Directory -Path $out
Copy-Item "$work\source\build\D3DCompiler_43.dll","$project\build\reFrameworkHost.exe" $out
Copy-Item "$project\build\Prototype\D3DCompiler_43.dll" "$out\reFramework.dll"
Copy-Item "$work\source\MeshCompatibility.LICENSE" $out
Copy-Item "$project\third_party\RebirthUI\LICENSE.txt" "$out\RebirthUI.LICENSE"
Copy-Item "$project\third_party\rebirth_addr\LICENSE" "$out\rebirth_addr.LICENSE"
Write-Output "Local compatibility fixture $out"
