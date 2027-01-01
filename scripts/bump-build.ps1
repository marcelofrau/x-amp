<#
.SYNOPSIS
    Increments or sets the tracked build number (build_counter.txt) and syncs version files.

.DESCRIPTION
    Updates build_counter.txt, version.txt, X-Amp/Package.appxmanifest, and X-Amp/Core/Version.h
    with <Major.Minor.Patch>.<build number> (for example 0.2.7.12).

.PARAMETER Set
    Optional explicit build number (0..65535). When omitted, increments the current build number by 1.

.EXAMPLE
    pwsh ./scripts/bump-build.ps1
    pwsh ./scripts/bump-build.ps1 -Set 12
#>
param(
    [int]$Set = -1
)

$ErrorActionPreference = 'Stop'
. (Join-Path $PSScriptRoot 'common.ps1')

$current = Get-XAmpBuildNumber
$next = if ($PSBoundParameters.ContainsKey('Set')) { $Set } else { $current + 1 }
if ($next -lt 0 -or $next -gt 65535) {
    throw "Build number must be between 0 and 65535 (got $next)"
}

$fullVersion = Set-XAmpVersion -BuildNumber $next
Write-Host "X-Amp build number: $current -> $next (version $fullVersion)" -ForegroundColor Green
