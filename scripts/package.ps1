param(
    [ValidateSet("Debug", "Release")]
    [string]$Configuration = "Release",
    
    [ValidateSet("x64", "x86", "ARM")]
    [string]$Platform = "x64"
)

$ErrorActionPreference = "Stop"

Write-Host "Packaging X-Amp ($Configuration|$Platform)..." -ForegroundColor Cyan

# Ensure build exists
$buildPath = "X-Amp\bin\$Platform\$Configuration"
if (-not (Test-Path $buildPath)) {
    Write-Host "Build not found. Running build first..."
    & ".\scripts\build.ps1" -Configuration $Configuration -Platform $Platform
}

# Find MSAppDeploy
$vswhere = "${env:ProgramFiles(x86)}\Microsoft Visual Studio\Installer\vswhere.exe"
$msbuildPath = & $vswhere -latest -requires Microsoft.Component.MSBuild -find "MSBuild\**\Bin\MSBuild.exe" | Select-Object -First 1

if (-not $msbuildPath) {
    Write-Error "MSBuild not found."
    exit 1
}

# Create package
& $msbuildPath "X-Amp\X-Amp.csproj" /p:Configuration=$Configuration /p:Platform=$Platform /p:GenerateAppxPackageOnBuild=true /p:AppxBundle=Never /p:AppxPackageDir="..\AppPackages\" /v:minimal

if ($LASTEXITCODE -ne 0) {
    Write-Error "Packaging failed!"
    exit $LASTEXITCODE
}

# Create zip
$appxPackages = Get-ChildItem -Path "AppPackages" -Filter "*.appx" -ErrorAction SilentlyContinue
if ($appxPackages) {
    foreach ($appx in $appxPackages) {
        $zipPath = "$($appx.FullName).zip"
        Compress-Archive -Path $appx.FullName -DestinationPath $zipPath -Force
        Write-Host "Created: $zipPath" -ForegroundColor Green
    }
}

Write-Host "Packaging complete!" -ForegroundColor Green
Write-Host "Artifacts in: AppPackages\" -ForegroundColor Cyan
