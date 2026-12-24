<#
.SYNOPSIS
    WinBridge Full Cross-Matrix GUI Test Harness (for real Windows 8.1 / 7 Desktop Session)
    Author: Ervin (2026) | License: MIT
.DESCRIPTION
    Tests 20+ real Windows 10/11 GUI applications across every combination:
      1. Raw_Win81          (Baseline without WinBridge)
      2. Portable_Win10_GPU (winbridge-run --os=win10)
      3. Portable_Win10_SW  (winbridge-run --os=win10 + software GPU env/flags)
      4. Portable_Win11_GPU (winbridge-run --os=win11)
      5. Portable_Win11_SW  (winbridge-run --os=win11 + software GPU env/flags)
      6. IFEO_Win10         (winbridge-cli enable --os=win10 --ifeo -> direct launch -> disable)
    Captures live desktop screenshots, exit/crash codes, and PE import scans.
#>
param(
    [string]$Phase = "phase1",
    [string]$WbRoot = "C:\WinBridgeTest",
    [string]$MegaRoot = "C:\WinBridgeMega"
)

$ErrorActionPreference = "Continue"
Add-Type -AssemblyName System.Windows.Forms, System.Drawing

$outDir = Join-Path $MegaRoot "results"
$ssDir  = Join-Path $MegaRoot "screenshots\$Phase"
New-Item -ItemType Directory -Force $outDir, $ssDir | Out-Null

function Take-DesktopScreenshot([string]$path) {
    try {
        $bounds = [System.Windows.Forms.Screen]::PrimaryScreen.Bounds
        $bmp = New-Object System.Drawing.Bitmap $bounds.Width, $bounds.Height
        $g = [System.Drawing.Graphics]::FromImage($bmp)
        $g.CopyFromScreen($bounds.Location, [System.Drawing.Point]::Empty, $bounds.Size)
        $bmp.Save($path, [System.Drawing.Imaging.ImageFormat]::Png)
        $g.Dispose(); $bmp.Dispose()
        return $true
    } catch { return $false }
}

function Format-ExitCode([int]$code) {
    $u = [uint32]([BitConverter]::ToUInt32([BitConverter]::GetBytes($code), 0))
    switch ($u) {
        0xC0000139 { return "FAIL_0xC0000139(ENTRYPOINT)" }
        0xC0000135 { return "FAIL_0xC0000135(DLL_MISSING)" }
        0xC0000005 { return "FAIL_0xC0000005(ACCESS_VIOLATION)" }
        0xC0000409 { return "FAIL_0xC0000409(STACK_BUFFER)" }
        0xC000007B { return "FAIL_0xC000007B(BAD_IMAGE)" }
        0x80000003 { return "FAIL_0x80000003(BREAKPOINT)" }
        193        { return "FAIL_ERR193(SUBSYSTEM10)" }
        3          { return "FAIL_ERR3(CREATEPROC)" }
        default    { return ("FAIL_EXIT({0}/0x{1:X8})" -f $code, $u) }
    }
}

function Cleanup-App([string]$procName, [int]$wrapperPid) {
    if ($wrapperPid -gt 0) {
        Stop-Process -Id $wrapperPid -Force -ErrorAction SilentlyContinue
    }
    if ($procName) {
        Get-Process -Name $procName -ErrorAction SilentlyContinue | Stop-Process -Force -ErrorAction SilentlyContinue
    }
    # Also dismiss any leftover WerFault / crash dialogs
    Get-Process -Name "WerFault","dwwin" -ErrorAction SilentlyContinue | Stop-Process -Force -ErrorAction SilentlyContinue
    Start-Sleep -Milliseconds 400
}

function Run-SingleCombination($app, [string]$mode, [ref]$screenshotTaken) {
    $archDir = Join-Path $WbRoot $app.Arch
    $runner  = Join-Path $archDir "winbridge-run.exe"
    $cli     = Join-Path $archDir "winbridge-cli.exe"
    $exe     = $app.ExePath
    $procPat = $app.ProcName
    $workDir = Split-Path $exe -Parent

    # Set/clear software GPU env vars
    $isSw = ($mode -match "_SW$")
    if ($isSw) {
        $env:QT_OPENGL = "software"
        $env:QSG_RHI_BACKEND = "software"
        $env:LIBGL_ALWAYS_SOFTWARE = "1"
        $env:WGPU_BACKEND = "gl"
    } else {
        Remove-Item Env:QT_OPENGL, Env:QSG_RHI_BACKEND, Env:LIBGL_ALWAYS_SOFTWARE, Env:WGPU_BACKEND -ErrorAction SilentlyContinue
    }

    $extraArgs = @()
    if ($app.BaseArgs) { $extraArgs += $app.BaseArgs }
    if ($isSw -and $app.SwArgs) { $extraArgs += $app.SwArgs }

    $ifeoEnabled = $false
    $p = $null
    $status = "UNKNOWN"
    $winTitle = ""
    $elapsedMs = 0

    try {
        if ($mode -eq "Raw_Win81") {
            $psi = New-Object System.Diagnostics.ProcessStartInfo
            $psi.FileName = $exe
            $psi.Arguments = ($extraArgs -join " ")
            $psi.WorkingDirectory = $workDir
            $psi.UseShellExecute = $false
            $p = [System.Diagnostics.Process]::Start($psi)
        } elseif ($mode -eq "IFEO_Win10") {
            & $cli enable $exe --os=win10 --ifeo | Out-Null
            $ifeoEnabled = $true
            $psi = New-Object System.Diagnostics.ProcessStartInfo
            $psi.FileName = $exe
            $psi.Arguments = ($extraArgs -join " ")
            $psi.WorkingDirectory = $workDir
            $psi.UseShellExecute = $false
            $psi.EnvironmentVariables["PATH"] = "$archDir;$archDir\win10_shims;" + $env:PATH
            $p = [System.Diagnostics.Process]::Start($psi)
        } else {
            $osFlag = if ($mode -match "Win11") { "--os=win11" } else { "--os=win10" }
            $argList = @($osFlag, "`"$exe`"") + $extraArgs
            $psi = New-Object System.Diagnostics.ProcessStartInfo
            $psi.FileName = $runner
            $psi.Arguments = ($argList -join " ")
            $psi.WorkingDirectory = $workDir
            $psi.UseShellExecute = $false
            $psi.CreateNoWindow = $true
            $p = [System.Diagnostics.Process]::Start($psi)
        }
    } catch {
        $errMsg = $_.Exception.Message
        if ($errMsg -match "193|gecerli|geçerli|valid Win32") {
            $status = "FAIL_ERR193(SUBSYSTEM10)"
        } else {
            $status = "FAIL_START(" + $errMsg.Substring(0, [Math]::Min(45, $errMsg.Length)) + ")"
        }
        if ($ifeoEnabled) { & $cli disable $exe | Out-Null }
        return [PSCustomObject]@{ Mode = $mode; Status = $status; WindowTitle = ""; ElapsedMs = 0 }
    }

    # Poll up to 6.5 seconds for a real visible GUI window
    $sw = [System.Diagnostics.Stopwatch]::StartNew()
    $maxWaitMs = if ($app.Heavy) { 7500 } else { 5000 }
    $foundWin = $false
    while ($sw.ElapsedMilliseconds -lt $maxWaitMs) {
        Start-Sleep -Milliseconds 400
        # Check target process(es) by name (handles Electron/Chrome/winbridge-run child processes)
        $procs = Get-Process -Name $procPat -ErrorAction SilentlyContinue
        foreach ($pr in $procs) {
            try {
                if ($pr.MainWindowHandle -ne [IntPtr]::Zero -and $pr.MainWindowTitle -ne "") {
                    $foundWin = $true
                    $winTitle = $pr.MainWindowTitle
                    break
                }
            } catch {}
        }
        if ($foundWin) {
            # Wait 1.2s more to confirm it doesn't crash right after window creation
            Start-Sleep -Milliseconds 1200
            $stillAlive = @(Get-Process -Name $procPat -ErrorAction SilentlyContinue).Count -gt 0
            if ($stillAlive) {
                $status = "PASS_WINDOW"
                if ($mode -ne "Raw_Win81" -and (-not $screenshotTaken.Value)) {
                    $ssFile = Join-Path $ssDir ($app.Id + ".png")
                    if (Take-DesktopScreenshot $ssFile) { $screenshotTaken.Value = $true }
                }
            } else {
                $status = "FAIL_POST_WIN_CRASH"
            }
            break
        }
        if ($p -and $p.HasExited) {
            # For launchers that spawn child process (VS Code / Chrome), check if child is alive
            $childAlive = @(Get-Process -Name $procPat -ErrorAction SilentlyContinue).Count -gt 0
            if (-not $childAlive) {
                $status = Format-ExitCode $p.ExitCode
                break
            }
        }
    }
    $sw.Stop()
    $elapsedMs = [int]$sw.ElapsedMilliseconds

    if ($status -eq "UNKNOWN") {
        $alive = @(Get-Process -Name $procPat -ErrorAction SilentlyContinue)
        if ($alive.Count -gt 0) {
            $hasHandle = ($alive | Where-Object { $_.MainWindowHandle -ne [IntPtr]::Zero }).Count -gt 0
            if ($hasHandle) {
                $status = "PASS_WINDOW"
                if ($mode -ne "Raw_Win81" -and (-not $screenshotTaken.Value)) {
                    $ssFile = Join-Path $ssDir ($app.Id + ".png")
                    if (Take-DesktopScreenshot $ssFile) { $screenshotTaken.Value = $true }
                }
            } else {
                $status = "ALIVE_NOWIN"
            }
        } elseif ($p -and $p.HasExited) {
            $status = Format-ExitCode $p.ExitCode
        } else {
            $status = "TIMEOUT_EXITED"
        }
    }

    Cleanup-App $procPat ($p.Id)
    # Also clean up temp _wb_tmp_* copies if any remained after forced kill
    Get-ChildItem $workDir -Filter "_wb_tmp_*.exe" -ErrorAction SilentlyContinue | Remove-Item -Force -ErrorAction SilentlyContinue
    if ($ifeoEnabled) { & $cli disable $exe | Out-Null }

    return [PSCustomObject]@{
        Mode        = $mode
        Status      = $status
        WindowTitle = $winTitle
        ElapsedMs   = $elapsedMs
    }
}

# Build dynamic catalog of all staged GUI apps
$appsRoot = Join-Path $MegaRoot "apps"
$catalog = @()
function Add-App($id, $name, $cat, $arch, $exePath, $procName, $baseArgs, $swArgs, $heavy) {
    if ($exePath -and (Test-Path $exePath)) {
        $script:catalog += [PSCustomObject]@{
            Id = $id; Name = $name; Category = $cat; Arch = $arch
            ExePath = $exePath; ProcName = $procName
            BaseArgs = $baseArgs; SwArgs = $swArgs; Heavy = $heavy
        }
    }
}

function Find-Exe($subDir, $pattern) {
    $d = Join-Path $appsRoot $subDir
    if (-not (Test-Path $d)) { return $null }
    $f = Get-ChildItem $d -Recurse -Filter $pattern -ErrorAction SilentlyContinue | Select-Object -First 1
    if ($f) { return $f.FullName } else { return $null }
}

Add-App "vscode"         "VS Code (Electron)"        "Electron/Chromium" "x64" (Find-Exe "vscode" "Code.exe")                 "Code"          @("--no-sandbox","--user-data-dir=C:\WinBridgeMega\tmp\vscode") @("--disable-gpu") $true
Add-App "chrome2026"     "Google Chrome 2026"        "Chromium"          "x64" (Find-Exe "chrome2026" "chrome.exe")           "chrome"        @("--no-sandbox","--no-first-run","--user-data-dir=C:\WinBridgeMega\tmp\chr") @("--disable-gpu") $true
Add-App "edge2026"       "Microsoft Edge 2026"       "Chromium"          "x64" (Find-Exe "edge2026" "msedge.exe")             "msedge"        @("--no-sandbox","--no-first-run","--user-data-dir=C:\WinBridgeMega\tmp\edg") @("--disable-gpu") $true
Add-App "blender"        "Blender 5.3 (3D)"          "3D/OpenGL"         "x64" (Find-Exe "blender" "blender.exe")             "blender"       @() @() $true
Add-App "obs"            "OBS Studio 33.0 (Qt6)"     "Qt6/DirectX"       "x64" (Find-Exe "obs" "obs64.exe")                   "obs64"         @() @() $true
Add-App "paintdotnet"    "Paint.NET 5.2 (.NET 9)"    ".NET 9/Direct2D"   "x64" (Find-Exe "paintdotnet" "paintdotnet.exe")     "paintdotnet"   @() @() $true
Add-App "alacritty"      "Alacritty 0.17 (Rust)"     "Rust/OpenGL"       "x64" (Find-Exe "alacritty" "Alacritty*.exe")        "Alacritty*"    @() @() $false
Add-App "wezterm"        "WezTerm (Rust/GPU)"        "Rust/GPU"          "x64" (Find-Exe "wezterm" "wezterm-gui.exe")         "wezterm-gui"   @() @() $false
Add-App "rustdesk"       "RustDesk 1.5 (Flutter)"    "Flutter/Rust"      "x64" (Find-Exe "rustdesk" "rustdesk*.exe")          "rustdesk*"     @() @() $true
Add-App "localsend"      "LocalSend 1.19 (Flutter)"  "Flutter"           "x64" (Find-Exe "localsend" "localsend_app.exe")     "localsend_app" @() @() $false
Add-App "cpeditor"       "CP Editor 7.1 (Qt6)"       "Qt6"               "x64" (Find-Exe "cpeditor" "cpeditor.exe")           "cpeditor"      @() @() $false
Add-App "telegram"       "Telegram Desktop (Qt6)"    "Qt6"               "x64" (Find-Exe "telegram" "Telegram.exe")           "Telegram"      @() @() $false
Add-App "vlc"            "VLC Media Player"          "Qt/Media"          "x64" (Find-Exe "vlc" "vlc.exe")                     "vlc"           @("--no-qt-privacy-ask") @() $false
Add-App "notepadpp_x64"  "Notepad++ (x64)"           "Native Win32"      "x64" (Find-Exe "notepadpp" "notepad++.exe")         "notepad++"     @() @() $false
Add-App "notepadpp_x86"  "Notepad++ 8.9 (x86)"       "Native Win32 x86"  "x86" (Find-Exe "npp_x86" "notepad++.exe")           "notepad++"     @() @() $false
Add-App "sumatrapdf_x64" "SumatraPDF 3.5 (x64)"      "Win32/Direct2D"    "x64" (Find-Exe "sumatrapdf" "SumatraPDF*.exe")      "SumatraPDF*"   @() @() $false
Add-App "sumatrapdf_x86" "SumatraPDF 3.5 (x86)"      "Win32/Direct2D x86" "x86" (Find-Exe "sumatrapdf_x86" "SumatraPDF*.exe") "SumatraPDF*"   @() @() $false
Add-App "everything_x64" "Everything 1.4 (x64)"      "Native Win32"      "x64" (Find-Exe "everything_x64" "Everything.exe")   "Everything"    @("-nodb") @() $false
Add-App "everything_x86" "Everything 1.4 (x86)"      "Native Win32 x86"  "x86" (Find-Exe "everything_x86" "Everything.exe")   "Everything"    @("-nodb") @() $false
Add-App "7zfm"           "7-Zip File Manager (x64)"  "Native Win32"      "x64" "C:\Program Files\7-Zip\7zFM.exe"              "7zFM"          @() @() $false
Add-App "spotify_setup"  "Spotify Installer (CEF)"   "CEF/Installer"     "x86" (Find-Exe "spotify_setup" "SpotifySetup.exe")  "Spotify*"      @() @() $false

$modes = @("Raw_Win81", "Portable_Win10_GPU", "Portable_Win10_SW", "Portable_Win11_GPU", "Portable_Win11_SW", "IFEO_Win10")
$allResults = @()
$logFile = Join-Path $outDir "progress_$Phase.log"
"=== WinBridge Mega GUI Matrix ($Phase) | Apps: $($catalog.Count) | Modes: $($modes.Count) ===" | Set-Content $logFile -Encoding UTF8

$idx = 0
foreach ($app in $catalog) {
    $idx++
    $cli = Join-Path (Join-Path $WbRoot $app.Arch) "winbridge-cli.exe"
    $scanJson = ""
    try { $scanJson = (& $cli scan $app.ExePath --json 2>$null) -join "" } catch {}

    $ssTaken = $false
    $row = [ordered]@{
        Id       = $app.Id
        Name     = $app.Name
        Category = $app.Category
        Arch     = $app.Arch
        ExePath  = $app.ExePath
        ScanJson = $scanJson
        Modes    = [ordered]@{}
    }
    Add-Content $logFile ("[{0}/{1}] Testing {2} ({3}, {4})..." -f $idx, $catalog.Count, $app.Name, $app.Category, $app.Arch)
    foreach ($m in $modes) {
        $res = Run-SingleCombination $app $m ([ref]$ssTaken)
        $row.Modes[$m] = $res
        Add-Content $logFile ("    {0,-20} => {1} ({2}ms) {3}" -f $m, $res.Status, $res.ElapsedMs, $res.WindowTitle)
    }
    $row.Screenshot = $ssTaken
    $allResults += [PSCustomObject]$row
}

$allResults | ConvertTo-Json -Depth 6 | Set-Content (Join-Path $outDir "matrix_$Phase.json") -Encoding UTF8
Add-Content $logFile "=== MATRIX $Phase COMPLETE ==="
