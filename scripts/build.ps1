[CmdletBinding()]
param(
    [ValidateSet("Debug", "Release")]
    [string]$Configuration = "Debug",

    [ValidateSet("x64")]
    [string]$Platform = "x64"
)

$ErrorActionPreference = "Stop"
& (Join-Path $PSScriptRoot 'fetch-ffmpeg.ps1')
. (Join-Path $PSScriptRoot 'common.ps1')
Initialize-XAmpToolchain

Write-Host "Configuring X-Amp app ($Configuration|$Platform)..." -ForegroundColor Cyan
Initialize-XAmpSolution

& cmake --build $appBuild --config $Configuration --target X-Amp -- /m
if ($LASTEXITCODE -ne 0) { exit $LASTEXITCODE }

Write-Host "Configuring X-Amp tests ($Configuration|$Platform)..." -ForegroundColor Cyan
& cmake -S (Join-Path $repoRoot "tests") -B $testBuild @generatorArgs
if ($LASTEXITCODE -ne 0) { exit $LASTEXITCODE }

& cmake --build $testBuild --config $Configuration --target X-Amp.Tests -- /m
if ($LASTEXITCODE -ne 0) { exit $LASTEXITCODE }

$testExe = Join-Path $testBuild "X-Amp.Tests\$Configuration\X-Amp.Tests.exe"
& $testExe
if ($LASTEXITCODE -ne 0) { exit $LASTEXITCODE }

[xml]$manifest = Get-Content -Raw (Join-Path $repoRoot 'X-Amp\Package.appxmanifest')
Invoke-XAmpArtifactCleanup -Configuration $Configuration -Platform $Platform -CurrentVersion $manifest.Package.Identity.Version -Keep 3

Write-Host "Build and tests succeeded." -ForegroundColor Green
