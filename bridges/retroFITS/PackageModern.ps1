# Preflight the client's own ZIP without distributing framework files.
param([Parameter(Mandatory)][string] $RetroFits)
$ErrorActionPreference = 'Stop'
$project = (Resolve-Path "$PSScriptRoot\..\..").Path
$fits = (Resolve-Path $RetroFits).Path
$work = Join-Path $project ("build\dual-" + [guid]::NewGuid().ToString("N"))
$archive = "$fits\build\retroFITS-dual.zip"
Expand-Archive -LiteralPath $archive -DestinationPath $work
$package = "$work\End\Binaries\Win64\reFramework\Mods\retroFITS"
$files = @(Get-ChildItem -LiteralPath $work -Recurse -File -Include '*.dll','*.exe' | Where-Object Extension -In '.dll','.exe')
if ($files.Count -ne 1 -or $files[0].FullName -ne "$package\D3DCompiler_43.dll" -or
    (Get-FileHash $files[0].FullName).Hash -ne (Get-FileHash "$fits\build\D3DCompiler_43.dll").Hash) {
    throw 'Expected the single standalone client DLL in the nested package'
}
& "$project\build\reFrameworkCheck.exe" --package $package
if ($LASTEXITCODE) { throw 'Dual-mode package validation failed' }
Write-Host "Verified $archive"
