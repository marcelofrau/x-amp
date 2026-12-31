#Requires -Version 7.0
[CmdletBinding()]
param(
    [string]$Version = '8.1.2'
)

$ErrorActionPreference = 'Stop'
$repoRoot = Split-Path $PSScriptRoot -Parent
$packagesDir = Join-Path $repoRoot 'packages'
$targetDir = Join-Path $packagesDir "FFmpegInteropX.UWP.FFmpeg.$Version"
$marker = Join-Path $targetDir 'include\libavformat\avformat.h'

if (Test-Path -LiteralPath $marker) {
    Write-Host "FFmpeg UWP $Version already present at $targetDir" -ForegroundColor DarkGray
    return
}

New-Item -ItemType Directory -Force -Path $packagesDir | Out-Null
$nupkg = Join-Path $packagesDir "FFmpegInteropX.UWP.FFmpeg.$Version.nupkg"
$url = "https://api.nuget.org/v3-flatcontainer/ffmpeginteropx.uwp.ffmpeg/$Version/ffmpeginteropx.uwp.ffmpeg.$Version.nupkg"

Write-Host "Downloading FFmpegInteropX.UWP.FFmpeg $Version..." -ForegroundColor Cyan
& curl.exe --fail --location --silent --show-error --output $nupkg $url
if ($LASTEXITCODE -ne 0) {
    throw "Failed to download FFmpegInteropX.UWP.FFmpeg $Version from $url"
}

if (Test-Path -LiteralPath $targetDir) {
    Remove-Item -LiteralPath $targetDir -Recurse -Force
}
Add-Type -AssemblyName System.IO.Compression.FileSystem
[System.IO.Compression.ZipFile]::ExtractToDirectory($nupkg, $targetDir)
Remove-Item -LiteralPath $nupkg -Force

if (-not (Test-Path -LiteralPath $marker)) {
    throw "FFmpegInteropX.UWP.FFmpeg $Version extracted, but expected headers were not found at $marker."
}
Write-Host "FFmpeg UWP $Version ready at $targetDir" -ForegroundColor Green
