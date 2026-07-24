param(
    [ValidateSet("Debug", "Release")]
    [string]$Configuration = "Debug",
    
    [ValidateSet("x64", "x86", "ARM")]
    [string]$Platform = "x64"
)

$ErrorActionPreference = "Stop"

# Find MSBuild
$vswhere = "${env:ProgramFiles(x86)}\Microsoft Visual Studio\Installer\vswhere.exe"
$msbuildPath = & $vswhere -latest -requires Microsoft.Component.MSBuild -find "MSBuild\**\Bin\MSBuild.exe" | Select-Object -First 1

if (-not $msbuildPath) {
    Write-Error "MSBuild not found. Install Visual Studio 2022 with UWP workload."
    exit 1
}

Write-Host "Building X-Amp ($Configuration|$Platform)..." -ForegroundColor Cyan
Write-Host "MSBuild: $msbuildPath"

& $msbuildPath "X-Amp.sln" /p:Configuration=$Configuration /p:Platform=$Platform /v:minimal

if ($LASTEXITCODE -ne 0) {
    Write-Error "Build failed!"
    exit $LASTEXITCODE
}

Write-Host "Build succeeded!" -ForegroundColor Green
