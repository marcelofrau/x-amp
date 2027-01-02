[CmdletBinding()]
param(
    [ValidateSet('Debug', 'Release')]
    [string]$Configuration = 'Debug',

    [switch]$SkipBuild,

    [switch]$Reset,

    [string]$RestoreLocalState
)

$ErrorActionPreference = 'Stop'
$repoRoot = Split-Path $PSScriptRoot -Parent

if (Get-Process -Name 'X-Amp' -ErrorAction SilentlyContinue) {
    throw 'Close X-Amp before running this script.'
}
if (-not $SkipBuild) {
    & (Join-Path $PSScriptRoot 'build.ps1') -Configuration $Configuration
    if ($LASTEXITCODE -ne 0) { throw "Build failed ($LASTEXITCODE)." }
}

$buildDir = Join-Path $repoRoot "build\app-x64\X-Amp\$Configuration"
$recipePath = Join-Path $buildDir 'X-Amp.build.appxrecipe'
$manifestPath = Join-Path $buildDir 'AppxManifest.xml'
if (-not (Test-Path -LiteralPath $recipePath -PathType Leaf) -or
    -not (Test-Path -LiteralPath $manifestPath -PathType Leaf)) {
    throw "Build output not found in $buildDir. Run without -SkipBuild first."
}

[xml]$manifest = Get-Content -LiteralPath $manifestPath -Raw
[xml]$recipe = Get-Content -LiteralPath $recipePath -Raw
$version = $manifest.Package.Identity.Version
$identity = $manifest.Package.Identity.Name
$publisher = $manifest.Package.Identity.Publisher
$applicationId = $manifest.Package.Applications.Application.Id
$layout = Join-Path $env:LOCALAPPDATA "X-Amp-Dev\layout\$Configuration"
$layoutFull = [System.IO.Path]::GetFullPath($layout).TrimEnd('\') + '\'
New-Item -ItemType Directory -Path $layout -Force | Out-Null
$files = @($recipe.SelectNodes("//*[local-name()='AppxPackagedFile']"))
if ($files.Count -eq 0) { throw "No packaged files listed in $recipePath." }
foreach ($file in $files) {
    $source = [uri]::UnescapeDataString($file.Include)
    $target = [System.IO.Path]::GetFullPath((Join-Path $layout $file.PackagePath))
    if (-not $target.StartsWith($layoutFull, [System.StringComparison]::OrdinalIgnoreCase)) {
        throw "Invalid package path in recipe: $($file.PackagePath)"
    }
    New-Item -ItemType Directory -Path (Split-Path $target -Parent) -Force | Out-Null
    Copy-Item -LiteralPath $source -Destination $target -Force
}
Copy-Item -LiteralPath $manifestPath -Destination (Join-Path $layout 'AppxManifest.xml') -Force

$dependencies = @($recipe.SelectNodes("//*[local-name()='ResolvedSDKReference']") |
    Where-Object { $_.Architecture -eq 'x64' })
if ($dependencies.Count -eq 0) {
    throw "No x64 framework packages found in $recipePath."
}
foreach ($dependency in $dependencies) {
    $dependencyPath = [uri]::UnescapeDataString($dependency.AppxLocation)
    if (-not (Test-Path -LiteralPath $dependencyPath -PathType Leaf)) {
        throw "Framework package not found: $dependencyPath"
    }
    $installedDependency = @(Get-AppxPackage -Name $dependency.Name |
        Where-Object { $_.Architecture -eq 'X64' -and [version]$_.Version -ge [version]$dependency.Version })
    if ($installedDependency.Count -eq 0) {
        Write-Host "Installing framework $($dependency.Name)..." -ForegroundColor Cyan
        Add-AppxPackage -Path $dependencyPath
    }
}

$existing = @(Get-AppxPackage -Name $identity | Where-Object { $_.Publisher -eq $publisher })
if ($existing.Count -gt 1) { throw "Multiple X-Amp packages found; no package was removed." }
$savedLocalState = $null
if ($RestoreLocalState) {
    if (-not (Test-Path -LiteralPath $RestoreLocalState -PathType Container)) {
        throw "LocalState backup not found: $RestoreLocalState"
    }
    if ($existing.Count -gt 0) {
        throw 'RestoreLocalState requires X-Amp to be uninstalled; it will not overwrite an existing installation.'
    }
    $savedLocalState = (Resolve-Path -LiteralPath $RestoreLocalState).ProviderPath
}
if ($existing.Count -eq 1 -and -not $existing[0].IsDevelopmentMode) {
    Write-Host 'An installed MSIX must be removed before switching to the development layout.' -ForegroundColor Yellow
    Write-Host 'LocalState files will be backed up and restored, but Windows settings and credentials may be lost.' -ForegroundColor Yellow
    if ((Read-Host 'Remove the existing X-Amp for this user? [y/N]') -notmatch '^(y|yes|s|sim)$') {
        throw 'Cancelled; the installed X-Amp was not removed.'
    }
    $family = $existing[0].PackageFamilyName
    if ($family -notmatch '^[A-Za-z0-9.-]+_[A-Za-z0-9]+$') { throw "Invalid package family name: $family" }
    $localState = Join-Path $env:LOCALAPPDATA "Packages\$family\LocalState"
    if (Test-Path -LiteralPath $localState -PathType Container) {
        $backup = Join-Path $env:LOCALAPPDATA ("X-Amp-Backups\msix-{0}-{1}" -f
            (Get-Date -Format 'yyyyMMdd-HHmmss'), [guid]::NewGuid().ToString('N'))
        New-Item -ItemType Directory -Path $backup -Force | Out-Null
        $savedLocalState = Join-Path $backup 'LocalState'
        Copy-Item -LiteralPath $localState -Destination $savedLocalState -Recurse -Force
        Write-Host "LocalState backup: $savedLocalState" -ForegroundColor Yellow
    }
    Remove-AppxPackage -Package $existing[0].PackageFullName
}

Write-Host "Registering X-Amp $version ($Configuration|x64) in developer mode..." -ForegroundColor Cyan
try {
    Add-AppxPackage -Register (Join-Path $layout 'AppxManifest.xml')
}
catch {
    if ($savedLocalState) {
        Write-Warning "Registration failed. Your backup is still at: $savedLocalState"
        Write-Warning "To retry and restore it, run: pwsh ./scripts/run.ps1 -SkipBuild -RestoreLocalState `"$savedLocalState`""
    }
    throw
}
$installed = @(Get-AppxPackage -Name $identity | Where-Object { $_.Publisher -eq $publisher })
if ($installed.Count -ne 1) {
    throw "Could not uniquely identify the installed package '$identity' for publisher '$publisher'."
}
if ($savedLocalState) {
    $destination = Join-Path $env:LOCALAPPDATA "Packages\$($installed[0].PackageFamilyName)\LocalState"
    New-Item -ItemType Directory -Path $destination -Force | Out-Null
    Get-ChildItem -LiteralPath $savedLocalState -Force | Copy-Item -Destination $destination -Recurse -Force
}

if ($Reset) {
    $family = $installed[0].PackageFamilyName
    if ($family -notmatch '^[A-Za-z0-9.-]+_[A-Za-z0-9]+$') {
        throw "Invalid package family name: $family"
    }
    $localState = Join-Path $env:LOCALAPPDATA "Packages\$family\LocalState"
    $files = @('config.ini', 'playlist.m3u8', 'winamp-it-really-whips-the-llamas-ass.mp3') |
        ForEach-Object { Join-Path $localState $_ } |
        Where-Object { Test-Path -LiteralPath $_ -PathType Leaf }
    if ($files.Count -gt 0) {
        $backup = Join-Path $env:LOCALAPPDATA ("X-Amp-Backups\{0}-{1}" -f
            (Get-Date -Format 'yyyyMMdd-HHmmss'), [guid]::NewGuid().ToString('N'))
        New-Item -ItemType Directory -Path $backup -ErrorAction Stop | Out-Null
        Write-Host "Moving first-run settings and playlist to backup: $backup" -ForegroundColor Yellow
        foreach ($file in $files) {
            Move-Item -LiteralPath $file -Destination $backup -ErrorAction Stop
        }
    }
    else {
        Write-Host 'No saved first-run settings or playlist found.' -ForegroundColor Yellow
    }
}

$appId = "$($installed[0].PackageFamilyName)!$applicationId"
Write-Host "Starting $appId..." -ForegroundColor Cyan
Start-Process explorer.exe -ArgumentList "shell:AppsFolder\$appId"
