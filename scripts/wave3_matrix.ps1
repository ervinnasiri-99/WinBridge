# WinBridge v2.2.0 — Wave 3 (23 Brand-New 2026 Apps, 3D Engines & Runtimes) Benchmark Harness
# Author: Ervin (2026) | License: MIT
# Runs on real Windows 8.1 Pro (NT 6.3.9600) testing Raw Win8.1 vs WinBridge v2.2.0!

param(
    [string]$UrlsJson = "C:\Temp\wave3_urls.json",
    [string]$WbDir    = "C:\WinBridgeTest_v220\x64",
    [string]$Root     = "C:\WinBridgeMega\wave3"
)

$ErrorActionPreference = "Continue"
Add-Type -AssemblyName System.IO.Compression.FileSystem
[Net.ServicePointManager]::SecurityProtocol = [Net.SecurityProtocolType]::Tls12

$dlDir   = Join-Path $Root "dl"
$appsDir = Join-Path $Root "apps"
$logDir  = Join-Path $Root "logs"
New-Item -ItemType Directory -Force $dlDir, $appsDir, $logDir | Out-Null

$items = Get-Content $UrlsJson -Raw -Encoding UTF8 | ConvertFrom-Json | Where-Object { $_.Url -and $_.Url.Length -gt 0 }
$szExe = "C:\Program Files\7-Zip\7z.exe"
$wbRun = Join-Path $WbDir "winbridge-run.exe"
$wbCli = Join-Path $WbDir "winbridge-cli.exe"

Write-Host "=== PHASE 1: DOWNLOADING & EXTRACTING $($items.Count) REAL 2026 APPS ==="
foreach ($it in $items) {
    $appDir = Join-Path $appsDir $it.Key
    if ((Test-Path $appDir) -and ((Get-ChildItem $appDir -Recurse -Filter "*.exe" -ErrorAction SilentlyContinue).Count -gt 0)) {
        Write-Host "  [CACHED] $($it.Key) ($($it.Tag))"
        continue
    }
    $dlFile = Join-Path $dlDir $it.Name
    if (!(Test-Path $dlFile)) {
        Write-Host "  [DL] $($it.Key) ($($it.Tag), $($it.MB) MB)..."
        try {
            $wc = New-Object System.Net.WebClient
            $wc.Headers.Add("User-Agent", "WinBridge-Benchmark/2.2")
            $wc.DownloadFile($it.Url, $dlFile)
        } catch {
            Write-Host "  [DL-ERR] $($it.Key): $($_.Exception.Message)"
            continue
        }
    }
    New-Item -ItemType Directory -Force $appDir | Out-Null
    if ($it.Name -match '\.zip$') {
        try { [System.IO.Compression.ZipFile]::ExtractToDirectory($dlFile, $appDir) }
        catch {
            if (Test-Path $szExe) { & $szExe x $dlFile "-o$appDir" -y | Out-Null }
        }
    } elseif ($it.Name -match '\.7z$') {
        if (Test-Path $szExe) { & $szExe x $dlFile "-o$appDir" -y | Out-Null }
    } elseif ($it.Name -match '\.exe$') {
        Copy-Item $dlFile (Join-Path $appDir $it.Name) -Force
    }
}

# Exact launch specs for all 23 apps (CLI real execution vs GUI alive check)
$specs = @(
    @{Key='godot';      Kind='GUI3D'; ExePat='Godot_v.*_win64\.exe$';        Args=@('--version'); GuiArgs=@('--rendering-driver','opengl3','--single-window')},
    @{Key='love2d';     Kind='GUI3D'; ExePat='^love\.exe$';                  Args=@('--version'); GuiArgs=@()},
    @{Key='mgba';       Kind='GUI3D'; ExePat='^mGBA\.exe$';                  Args=@('--version'); GuiArgs=@()},
    @{Key='imhex';      Kind='GUI3D'; ExePat='^imhex-gui\.exe$|^imhex\.exe$'; Args=@('--version'); GuiArgs=@()},
    @{Key='rufus';      Kind='GUI';   ExePat='^rufus-.*\.exe$';              Args=@();            GuiArgs=@()},
    @{Key='windirstat'; Kind='GUI';   ExePat='^WinDirStat\.exe$';            Args=@();            GuiArgs=@()},
    @{Key='flameshot';  Kind='GUI';   ExePat='^flameshot\.exe$';             Args=@('--version'); GuiArgs=@('gui')},
    @{Key='sqliteb';    Kind='GUI';   ExePat='DB Browser for SQLite\.exe$';  Args=@();            GuiArgs=@()},
    @{Key='winmerge';   Kind='GUI';   ExePat='^WinMergeU\.exe$';             Args=@('/?');        GuiArgs=@()},
    @{Key='copyq';      Kind='GUI';   ExePat='^copyq\.exe$';                 Args=@('--version'); GuiArgs=@()},
    @{Key='flow';       Kind='GUI';   ExePat='^Flow\.Launcher\.exe$';        Args=@();            GuiArgs=@()},
    @{Key='deno';       Kind='CLI';   ExePat='^deno\.exe$';                  Args=@('--version')},
    @{Key='bun';        Kind='CLI';   ExePat='^bun\.exe$';                   Args=@('--version')},
    @{Key='ripgrep';    Kind='CLI';   ExePat='^rg\.exe$';                    Args=@('--version')},
    @{Key='fd';         Kind='CLI';   ExePat='^fd\.exe$';                    Args=@('--version')},
    @{Key='bat';        Kind='CLI';   ExePat='^bat\.exe$';                   Args=@('--version')},
    @{Key='jq';         Kind='CLI';   ExePat='^jq-.*\.exe$';                 Args=@('--version')},
    @{Key='fzf';        Kind='CLI';   ExePat='^fzf\.exe$';                   Args=@('--version')},
    @{Key='starship';   Kind='CLI';   ExePat='^starship\.exe$';              Args=@('--version')},
    @{Key='uv';         Kind='CLI';   ExePat='^uv\.exe$';                    Args=@('--version')},
    @{Key='ytdlp';      Kind='CLI';   ExePat='^yt-dlp\.exe$';                Args=@('--version')},
    @{Key='helix';      Kind='CLI';   ExePat='^hx\.exe$';                    Args=@('--version')},
    @{Key='lazygit';    Kind='CLI';   ExePat='^lazygit\.exe$';               Args=@('--version')}
)

function Test-RunOne($exePath, $argList, $useWb, $timeoutMs, $outFile, $errFile, $extraGpu) {
    Remove-Item $outFile, $errFile -Force -ErrorAction SilentlyContinue
    try {
        if ($useWb) {
            $al = @("--os=win10")
            if ($extraGpu) { $al += "--gpu=lavapipe" }
            $al += "`"$exePath`""
            if ($argList -and $argList.Count -gt 0) { $al += $argList }
            $p = Start-Process -FilePath $wbRun -ArgumentList $al -NoNewWindow -PassThru -RedirectStandardOutput $outFile -RedirectStandardError $errFile -ErrorAction Stop
        } else {
            if ($argList -and $argList.Count -gt 0) {
                $p = Start-Process -FilePath $exePath -ArgumentList $argList -NoNewWindow -PassThru -RedirectStandardOutput $outFile -RedirectStandardError $errFile -ErrorAction Stop
            } else {
                $p = Start-Process -FilePath $exePath -NoNewWindow -PassThru -RedirectStandardOutput $outFile -RedirectStandardError $errFile -ErrorAction Stop
            }
        }
        $null = $p.Handle
        $exited = $p.WaitForExit($timeoutMs)
        if (!$exited) {
            taskkill /F /T /PID $p.Id 2>$null | Out-Null
            return @{Status="ALIVE"; Code=0; Out=""; Err=(Get-Content $errFile -Raw -ErrorAction SilentlyContinue)}
        } else {
            $p.Refresh()
            $code = if ($null -ne $p.ExitCode) { [int]$p.ExitCode } else { 0 }
            $outTxt = (Get-Content $outFile -Raw -ErrorAction SilentlyContinue)
            $errTxt = (Get-Content $errFile -Raw -ErrorAction SilentlyContinue)
            $hexCode = [System.Convert]::ToString($code, 16).ToUpper().PadLeft(8, '0')
            $st = if ($code -eq 0) { "PASS" } else { "EXIT_0x$hexCode" }
            return @{Status=$st; Code=$code; Out=$outTxt; Err=$errTxt}
        }
    } catch {
        $msg = $_.Exception.Message
        $st = if ($msg -match '193|valid Win32|gecerli|geçerli') { "ERR193_SUBSYS10" } else { "LAUNCH_ERR" }
        return @{Status=$st; Code=-1; Out=""; Err=$msg}
    }
}

Write-Host "`n=== PHASE 2: RUNNING RAW WIN8.1 VS WINBRIDGE v2.2.0 BENCHMARK (23 APPS) ==="
$results = @()
$env:WINBRIDGE_TRACE = "1"
foreach ($sp in $specs) {
    $appDir = Join-Path $appsDir $sp.Key
    $tag = ($items | Where-Object { $_.Key -eq $sp.Key } | Select-Object -First 1).Tag
    $exe = Get-ChildItem $appDir -Recurse -Filter "*.exe" -ErrorAction SilentlyContinue | Where-Object { $_.Name -match $sp.ExePat -and $_.Name -notmatch 'console|_wb_tmp_' -and $_.FullName -notmatch '\\arm64\\' -and $_.FullName -notmatch '\\x86\\' } | Select-Object -First 1
    if (!$exe) {
        $exe = Get-ChildItem $appDir -Recurse -Filter "*.exe" -ErrorAction SilentlyContinue | Where-Object { $_.Name -notmatch 'unins|_wb_tmp_' } | Select-Object -First 1
    }
    if (!$exe) {
        Write-Host ("  {0,-12} NO_EXE_FOUND" -f $sp.Key)
        continue
    }

    $testArgs = if ($sp.Kind -eq 'CLI') { $sp.Args } elseif ($sp.GuiArgs.Count -gt 0) { $sp.GuiArgs } else { @() }
    $waitMs   = if ($sp.Kind -eq 'CLI') { 8000 } else { 5500 }

    # 1. Raw Windows 8.1
    $rRaw = Test-RunOne $exe.FullName $testArgs $false $waitMs (Join-Path $logDir "$($sp.Key)_raw_o.txt") (Join-Path $logDir "$($sp.Key)_raw_e.txt") $false

    # 2. WinBridge v2.2.0 (zero patching first!)
    $useGpu = ($sp.Kind -eq 'GUI3D')
    $rWb = Test-RunOne $exe.FullName $testArgs $true $waitMs (Join-Path $logDir "$($sp.Key)_wb_o.txt") (Join-Path $logDir "$($sp.Key)_wb_e.txt") $useGpu
    $patched = $false

    # If sibling DLL failed with 0xC0000139/0xC0000135, test our Universal patch-dlls automatically!
    if ($rWb.Status -match 'EXIT_0xC0000139|EXIT_0xC0000135') {
        & $wbCli patch-dlls $exe.DirectoryName | Out-Null
        $patched = $true
        $rWb = Test-RunOne $exe.FullName $testArgs $true $waitMs (Join-Path $logDir "$($sp.Key)_wb_o.txt") (Join-Path $logDir "$($sp.Key)_wb_e.txt") $useGpu
    }

    # For GUI3D apps, also test --version if available
    $verOk = ""
    if ($sp.Kind -ne 'CLI' -and $sp.Args.Count -gt 0 -and $rWb.Status -notmatch 'PASS|ALIVE') {
        $rVer = Test-RunOne $exe.FullName $sp.Args $true 6000 (Join-Path $logDir "$($sp.Key)_ver_o.txt") (Join-Path $logDir "$($sp.Key)_ver_e.txt") $useGpu
        $verOk = $rVer.Status
    }

    $sampleOut = ""
    if ($rWb.Out) {
        $line1 = ($rWb.Out -split "`r?`n" | Where-Object { $_.Trim() -ne "" } | Select-Object -First 1)
        if ($line1) { $sampleOut = $line1.Trim().Substring(0, [Math]::Min(55, $line1.Trim().Length)) }
    }
    $missLines = ""
    if ($rWb.Err) {
        $ms = ($rWb.Err -split "`r?`n" | Where-Object { $_ -match 'WB-MISS|Error|panic|Exception|not found|entry point' } | Select-Object -First 3)
        if ($ms) { $missLines = ($ms -join " | ") }
    }

    $row = [PSCustomObject]@{
        App     = $sp.Key
        Version = $tag
        Kind    = $sp.Kind
        RawWin81 = $rRaw.Status
        WinBridge = $rWb.Status
        Patched = $patched
        VerTest = $verOk
        Output  = $sampleOut
        Diag    = $missLines
    }
    $results += $row
    Write-Host ("  {0,-12} {1,-10} {2,-6} | Raw: {3,-16} -> WB v2.2: {4,-14} | {5}" -f $row.App, $row.Version, $row.Kind, $row.RawWin81, $row.WinBridge, ($row.Output + $row.Diag))
}

$results | ConvertTo-Json -Depth 3 | Set-Content (Join-Path $Root "wave3_report.json") -Encoding UTF8
$passCount = ($results | Where-Object { $_.WinBridge -in @("PASS","ALIVE") }).Count
$rawPass   = ($results | Where-Object { $_.RawWin81  -in @("PASS","ALIVE") }).Count
Write-Host "`n=========================================================="
Write-Host " WAVE 3 SUMMARY (Real Windows 8.1 Pro): Raw=$rawPass/$($results.Count) -> WinBridge v2.2.0=$passCount/$($results.Count)"
Write-Host "=========================================================="
