# WinBridge Dev Environment Setup Helper (Run as Administrator to install WDK)
# Author: Ervin (2026) | License: MIT

Write-Host "=== WinBridge Full Dev Environment Setup (by Ervin) ===" -ForegroundColor Cyan

$isAdmin = ([Security.Principal.WindowsPrincipal][Security.Principal.WindowsIdentity]::GetCurrent()).IsInRole([Security.Principal.WindowsBuiltInRole]::Administrator)
if (-not $isAdmin) {
    Write-Host "Note: Installing Windows Driver Kit (WDK) requires Administrator privileges." -ForegroundColor Yellow
    Write-Host "Re-run this script from an elevated PowerShell window to install WDK for production winbridge.sys linking." -ForegroundColor Yellow
    exit 1
}

Write-Host "Installing Windows Driver Kit (WDK) via winget..." -ForegroundColor Green
winget install --id Microsoft.WindowsWDK --accept-package-agreements --accept-source-agreements
if ($LASTEXITCODE -eq 0) {
    Write-Host "WDK installed! Re-run 'cmake --preset x64-release && cmake --build --preset x64-release' to emit winbridge.sys." -ForegroundColor Green
}
