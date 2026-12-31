param(
    [switch]$Deep
)

$ErrorActionPreference = 'Stop'
$repoRoot = Split-Path $PSScriptRoot -Parent

Write-Host "Cleaning X-Amp build artifacts..." -ForegroundColor Cyan

$paths = @(
    "build",
    "AppPackages",
    "X-Amp\bin",
    "X-Amp\obj",
    "x64",
    "x86",
    "ARM"
)

foreach ($relative in $paths) {
    $full = Join-Path $repoRoot $relative
    if (Test-Path -LiteralPath $full) {
        Remove-Item -LiteralPath $full -Recurse -Force
        Write-Host "  Removed: $relative" -ForegroundColor Gray
    }
}

if ($Deep) {
    Write-Host "Deep clean: removing package caches..." -ForegroundColor Yellow
    foreach ($relative in @("X-Amp\packages", "packages")) {
        $full = Join-Path $repoRoot $relative
        if (Test-Path -LiteralPath $full) {
            Remove-Item -LiteralPath $full -Recurse -Force
            Write-Host "  Removed: $relative" -ForegroundColor Gray
        }
    }
}

Write-Host "Clean complete! (User LocalState is untouched.)" -ForegroundColor Green
