# Run this in an Administrator PowerShell window on your rented Windows GPU VM!
$ErrorActionPreference = "Stop"

Write-Host "=== 1. Creating short root workspace C:\WW (avoids UE long-path bugs) ===" -ForegroundColor Cyan
New-Item -ItemType Directory -Force -Path "C:\WW" | Out-Null
New-Item -ItemType Directory -Force -Path "C:\WW\Engine58" | Out-Null

Write-Host "=== 2. Installing Git & 7-Zip ===" -ForegroundColor Cyan
winget install --id Git.Git -e --silent --accept-package-agreements --accept-source-agreements
winget install --id 7zip.7zip -e --silent --accept-package-agreements --accept-source-agreements
$env:Path = [System.Environment]::GetEnvironmentVariable("Path","Machine") + ";" + [System.Environment]::GetEnvironmentVariable("Path","User")

Write-Host "=== 3. Installing VS 2022 Build Tools + exact MSVC v14.38 Toolchain + Win11 SDK ===" -ForegroundColor Cyan
$vsUrl = "https://aka.ms/vs/17/release/vs_buildtools.exe"
$vsExe = "$env:TEMP\vs_buildtools.exe"
Invoke-WebRequest -Uri $vsUrl -OutFile $vsExe
Start-Process -FilePath $vsExe -Wait -ArgumentList @(
    "--quiet", "--wait", "--norestart", "--nocache",
    "--add", "Microsoft.VisualStudio.Workload.VCTools",
    "--add", "Microsoft.VisualStudio.Component.VC.14.38.17.8.x86.x64",
    "--add", "Microsoft.VisualStudio.Component.Windows11SDK.22621"
)

Write-Host "=== 4. Cloning Whiskerwood-Project into C:\WW\Whiskerwood-Project ===" -ForegroundColor Cyan
if (-not (Test-Path "C:\WW\Whiskerwood-Project\.git")) {
    git clone https://github.com/Whiskerwood-Modding/Whiskerwood-Project.git "C:\WW\Whiskerwood-Project"
}

$steamPath = "C:\Program Files (x86)\Steam\steamapps\common\Whiskerwood"
if (Test-Path $steamPath) {
    Set-Content -Path "C:\WW\Whiskerwood-Project\GameInstallDirectory.txt" -Value $steamPath -NoNewline
    Write-Host "Set GameInstallDirectory.txt -> $steamPath" -ForegroundColor Green
} else {
    Write-Host "NOTE: Install Whiskerwood via Steam, then paste its folder path into C:\WW\Whiskerwood-Project\GameInstallDirectory.txt" -ForegroundColor Yellow
}

Write-Host "`n=== AUTOMATED SETUP COMPLETE! ===" -ForegroundColor Green
Write-Host "Next manual steps:"
Write-Host "  1. Download the custom UE 5.8 release zip from: https://github.com/Buckminsterfullerene02/UnrealEngine/releases"
Write-Host "     and extract it into C:\WW\Engine58 (using 7-Zip for 5x faster extraction)."
Write-Host "  2. Install Steam + Whiskerwood (if not already installed) and verify C:\WW\Whiskerwood-Project\GameInstallDirectory.txt."
Write-Host "  3. Right-click C:\WW\Whiskerwood-Project\Whiskerwood.uproject -> Switch Unreal Engine version -> C:\WW\Engine58, then open it!"
