$repoRoot = Split-Path $PSScriptRoot -Parent
$appBuild = Join-Path $repoRoot 'build\app-x64'
$testBuild = Join-Path $repoRoot 'build\tests-x64'

function Initialize-XAmpToolchain {
    $vswhere = "${env:ProgramFiles(x86)}\Microsoft Visual Studio\Installer\vswhere.exe"
    if (-not (Test-Path -LiteralPath $vswhere)) {
        throw 'Visual Studio Installer (vswhere.exe) was not found.'
    }

    $products = @(
        'Microsoft.VisualStudio.Product.Community',
        'Microsoft.VisualStudio.Product.Professional',
        'Microsoft.VisualStudio.Product.Enterprise'
    )
    $script:vs2022 = $null
    foreach ($product in $products) {
        $candidate = & $vswhere `
            -version '[17.0,18.0)' `
            -products $product `
            -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 `
            -property installationPath |
            Where-Object { Test-Path (Join-Path $_ 'Common7\IDE\devenv.exe') } |
            Select-Object -First 1
        if ($candidate) {
            $script:vs2022 = $candidate
            break
        }
    }

    if (-not $script:vs2022) {
        throw 'Visual Studio 2022 (Community/Professional/Enterprise) with the C++ x64 toolchain was not found.'
    }
    if (-not (Get-Command cmake -ErrorAction SilentlyContinue)) {
        throw 'CMake was not found on PATH.'
    }

    $script:generatorArgs = @(
        '-G', 'Visual Studio 17 2022',
        '-A', 'x64',
        '-T', 'v143,host=x64',
        "-DCMAKE_GENERATOR_INSTANCE=$vs2022"
    )
}

function Initialize-XAmpSolution {
    & cmake -S $repoRoot -B $appBuild @generatorArgs
    if ($LASTEXITCODE -ne 0) { throw "UWP CMake configuration failed ($LASTEXITCODE)." }
}

function Get-XAmpBaseVersion {
    $path = Join-Path $repoRoot 'version.txt'
    if (-not (Test-Path -LiteralPath $path)) {
        throw "Missing version file: $path"
    }
    $raw = (Get-Content -LiteralPath $path -Raw).Trim()
    if ($raw -notmatch '^(\d+\.\d+\.\d+)(?:\.\d+)?$') {
        throw "Invalid version in ${path}: '$raw'"
    }
    return $Matches[1]
}

function Get-XAmpBuildNumber {
    $path = Join-Path $repoRoot 'build_counter.txt'
    if (-not (Test-Path -LiteralPath $path)) { return 0 }
    $raw = (Get-Content -LiteralPath $path -Raw).Trim()
    if ($raw -notmatch '^\d+$') {
        throw "Invalid build number in ${path}: '$raw'"
    }
    $value = [int]$raw
    if ($value -lt 0 -or $value -gt 65535) {
        throw "Build number out of range (0..65535) in ${path}: $value"
    }
    return $value
}

function Set-XAmpVersion {
    param(
        [Parameter(Mandatory)][int]$BuildNumber,
        [string]$BaseVersion = ''
    )
    if ($BuildNumber -lt 0 -or $BuildNumber -gt 65535) {
        throw "Build number must be between 0 and 65535 (got $BuildNumber)"
    }
    if (-not $BaseVersion) { $BaseVersion = Get-XAmpBaseVersion }
    if ($BaseVersion -notmatch '^(\d+)\.(\d+)\.(\d+)$') {
        throw "BaseVersion must be Major.Minor.Patch (got '$BaseVersion')"
    }
    $major = [int]$Matches[1]
    $minor = [int]$Matches[2]
    $patch = [int]$Matches[3]
    $fullVersion = "$major.$minor.$patch.$BuildNumber"
    $utf8NoBom = New-Object System.Text.UTF8Encoding($false)

    $counterPath = Join-Path $repoRoot 'build_counter.txt'
    [System.IO.File]::WriteAllText($counterPath, "$BuildNumber`n", $utf8NoBom)

    $versionTxtPath = Join-Path $repoRoot 'version.txt'
    [System.IO.File]::WriteAllText($versionTxtPath, "$fullVersion`n", $utf8NoBom)

    $manifestPath = Join-Path $repoRoot 'X-Amp\Package.appxmanifest'
    $manifestRaw = [System.IO.File]::ReadAllText($manifestPath, $utf8NoBom)
    $manifestUpdated = [regex]::Replace(
        $manifestRaw,
        '(<Identity\b[^>]*\bVersion=")[^"]+(")',
        ('${1}' + $fullVersion + '${2}'),
        1
    )
    if ($manifestUpdated -eq $manifestRaw -and $manifestRaw -notmatch ('Version="' + [regex]::Escape($fullVersion) + '"')) {
        throw "Could not update Identity Version in $manifestPath"
    }
    [System.IO.File]::WriteAllText($manifestPath, $manifestUpdated, $utf8NoBom)

    $versionHeaderPath = Join-Path $repoRoot 'X-Amp\Core\Version.h'
    $headerContent = @"
#pragma once

namespace XAmp::Core
{
inline constexpr int kVersionMajor = $major;
inline constexpr int kVersionMinor = $minor;
inline constexpr int kVersionPatch = $patch;
inline constexpr int kVersionBuild = $BuildNumber;
inline constexpr const char* kAppName = "X-Amp";
inline constexpr const char* kAppVersionString = "$fullVersion";
}
"@ -replace "`r`n", "`n"
    [System.IO.File]::WriteAllText($versionHeaderPath, "$headerContent`n", $utf8NoBom)

    return $fullVersion
}

function Remove-XAmpOldArtifacts {
    param(
        [Parameter(Mandatory)][string]$Path,
        [Parameter(Mandatory)][string]$Pattern,
        [Parameter(Mandatory)][string]$Current,
        [int]$Keep = 3
    )
    if (-not (Test-Path -LiteralPath $Path)) { return }
    if ($Keep -lt 1) { $Keep = 1 }

    $items = @(Get-ChildItem -LiteralPath $Path | ForEach-Object {
        if ($_.Name -match $Pattern) {
            [pscustomobject]@{ Item = $_; Version = [version]$Matches[1] }
        }
    })
    if ($items.Count -eq 0) { return }

    $currentVer = [version]$Current
    $others = @($items.Version | Where-Object { $_ -ne $currentVer } | Sort-Object -Descending -Unique)
    $kept = @($currentVer) + @($others | Select-Object -First ($Keep - 1))
    foreach ($entry in $items) {
        if ($kept -contains $entry.Version) { continue }
        try {
            Remove-Item -LiteralPath $entry.Item.FullName -Recurse -Force -ErrorAction Stop
            Write-Host "Removed old artifact: $($entry.Item.FullName)" -ForegroundColor DarkGray
        } catch {
            Write-Warning "Could not remove $($entry.Item.FullName): $_"
        }
    }
}

function Invoke-XAmpArtifactCleanup {
    param(
        [Parameter(Mandatory)][ValidateSet('Debug', 'Release')][string]$Configuration,
        [Parameter(Mandatory)][string]$Platform,
        [Parameter(Mandatory)][string]$CurrentVersion,
        [int]$Keep = 3
    )
    $suffix = if ($Configuration -eq 'Debug') { '_Debug' } else { '' }
    $platEsc = [regex]::Escape($Platform)
    $sufEsc = [regex]::Escape($suffix)

    Remove-XAmpOldArtifacts `
        -Path (Join-Path $repoRoot "AppPackages\$Configuration") `
        -Pattern "^X-Amp_(\d+\.\d+\.\d+\.\d+)_${platEsc}${sufEsc}_Test$" `
        -Current $CurrentVersion -Keep $Keep

    Remove-XAmpOldArtifacts `
        -Path (Join-Path $repoRoot 'AppPackages') `
        -Pattern "^X-Amp_(\d+\.\d+\.\d+\.\d+)_${platEsc}${sufEsc}\.zip$" `
        -Current $CurrentVersion -Keep $Keep

    Remove-XAmpOldArtifacts `
        -Path (Join-Path $appBuild 'X-Amp\AppPackages\X-Amp') `
        -Pattern "^X-Amp_(\d+\.\d+\.\d+\.\d+)_${platEsc}${sufEsc}_Test$" `
        -Current $CurrentVersion -Keep $Keep

    Remove-XAmpOldArtifacts `
        -Path (Join-Path $appBuild "X-Amp\X-Amp.dir\$Configuration\Symbols") `
        -Pattern "^X-Amp_(\d+\.\d+\.\d+\.\d+)_${platEsc}${sufEsc}\.appxsym$" `
        -Current $CurrentVersion -Keep $Keep
}
