# WinBridge Mass PE Compatibility Benchmark (Scans hundreds of real binaries)
# Author: Ervin (2026) | License: MIT

param(
    [int]$MaxFiles = 300,
    [string]$CliPath = "d:\WinBridge\build\x64-release\bin\winbridge-cli.exe"
)

$roots = @(
    "C:\Program Files",
    "C:\Program Files (x86)",
    "$env:LOCALAPPDATA\Programs",
    "C:\Windows\System32"
)

$files = New-Object System.Collections.Generic.List[string]
foreach ($root in $roots) {
    if (-not (Test-Path $root)) { continue }
    $found = Get-ChildItem -Path $root -Include *.exe -Recurse -Depth 3 -ErrorAction SilentlyContinue |
        Where-Object { $_.Length -gt 8192 -and $_.Length -lt 60MB } |
        Select-Object -First ([int]($MaxFiles / $roots.Count) + 25)
    foreach ($f in $found) {
        if ($files.Count -lt $MaxFiles) { $files.Add($f.FullName) }
    }
}

Write-Host "=== WinBridge Mass Compatibility Benchmark ($($files.Count) real executables) ===" -ForegroundColor Cyan

$totalScanned = 0
$perfect100   = 0
$above95      = 0
$sumWin7      = 0.0
$sumWin81     = 0.0
$needsBypass7 = 0
$missingCounts = @{}

foreach ($path in $files) {
    $out = & $CliPath scan $path 2>$null
    if ($LASTEXITCODE -ne 0 -or -not $out) { continue }
    $txt = $out -join "`n"
    if ($txt -match "Windows 7 SP1 Score:\s+([\d\.]+)%") {
        $s7 = [double]$Matches[1]
        $sumWin7 += $s7
        $totalScanned++
        if ($s7 -ge 99.99) { $perfect100++ }
        if ($s7 -ge 95.0)  { $above95++ }
    }
    if ($txt -match "Windows 8\.1\s+Score:\s+([\d\.]+)%") {
        $sumWin81 += [double]$Matches[1]
    }
    if ($txt -match "\[Win7 Bypass Needed\]") {
        $needsBypass7++
    }
    foreach ($line in $out) {
        if ($line -match "^\s*\[!\]\s+([^\s\(]+)") {
            $key = $Matches[1].ToLowerInvariant()
            if ($missingCounts.ContainsKey($key)) { $missingCounts[$key]++ } else { $missingCounts[$key] = 1 }
        }
    }
}

if ($totalScanned -gt 0) {
    $avg7  = [math]::Round($sumWin7 / $totalScanned, 2)
    $avg81 = [math]::Round($sumWin81 / $totalScanned, 2)
    Write-Host "Scanned Valid EXEs:       $totalScanned" -ForegroundColor Green
    Write-Host "100% Covered EXEs:        $perfect100 ($([math]::Round(100*$perfect100/$totalScanned,1))%)" -ForegroundColor Green
    Write-Host ">= 95% Covered EXEs:      $above95 ($([math]::Round(100*$above95/$totalScanned,1))%)" -ForegroundColor Green
    Write-Host "Avg Win7 SP1 Score:       $avg7%" -ForegroundColor Cyan
    Write-Host "Avg Win8.1 Score:         $avg81%" -ForegroundColor Cyan
    Write-Host "Need Win7 Subsys Bypass:  $needsBypass7" -ForegroundColor Yellow
    Write-Host "`n--- Top 25 Missing Imports Across $totalScanned Real Executables ---" -ForegroundColor Magenta
    $missingCounts.GetEnumerator() | Sort-Object Value -Descending | Select-Object -First 25 | ForEach-Object {
        Write-Host ("  {0,4}x  {1}" -f $_.Value, $_.Key)
    }
}
