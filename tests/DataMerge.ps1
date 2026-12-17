param([Parameter(Mandatory)][string]$Directory)
$ErrorActionPreference = 'Stop'
$exe = (Resolve-Path '.\reFrameworkMerge.exe').Path
$null = New-Item -ItemType Directory $Directory
Push-Location $Directory
try {
    $base = "ID,HP,MP,Name`nCloud,100,5,Normal`nTifa,90,4,Default"
    $a = $base.Replace('100,5','110,5').Replace('Normal','"two, words"')
    $b = $base.Replace('100,5','100,6') + "`nGuest,120,8,New"
    Set-Content base.csv $base -Encoding Ascii
    Set-Content a.csv $a -Encoding Ascii
    Set-Content b.csv $b -Encoding Ascii
    & $exe base.csv out.csv base.csv a.csv base.csv b.csv base.csv a.csv
    if ($LASTEXITCODE -or (Get-Content out.csv)[1] -ne 'Cloud,110,6,"two, words"' -or
        (Get-Content out.csv)[3] -ne 'Guest,120,8,New') {throw 'Wrong merged output'}
    function Assert-RefusedMerge([string]$baseline,[string]$other,[int]$code) {
        Set-Content other.csv $other -Encoding Ascii
        & $exe base.csv bad.csv base.csv a.csv $baseline other.csv
        if ($LASTEXITCODE -ne $code -or (Test-Path bad.csv)) {throw 'Unsafe merge accepted'}
    }
    Assert-RefusedMerge base.csv $b.Replace('100,6','80,6') 2
    Assert-RefusedMerge a.csv $b 1
    Assert-RefusedMerge base.csv $b.Replace('MP','Magic') 1
    Assert-RefusedMerge base.csv $b.Replace('Tifa','Cloud') 1
    Assert-RefusedMerge base.csv $b.Replace('Tifa','Other') 1
    & $exe base.csv a.csv base.csv a.csv base.csv b.csv
    if ($LASTEXITCODE -ne 1 -or (Get-Content -Raw a.csv).TrimEnd() -ne $a) {throw 'Input overwrite'}
    Write-Host 'Data Object CSV merge, identical edits, conflicts, schema, and baseline guards passed'
} finally { Pop-Location }
exit 0
