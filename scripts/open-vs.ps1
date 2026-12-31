[CmdletBinding()]
param([switch]$NoOpen)

$ErrorActionPreference = 'Stop'
. (Join-Path $PSScriptRoot 'common.ps1')
Initialize-XAmpToolchain
Initialize-XAmpSolution

$solution = Join-Path $appBuild 'X-Amp.sln'
Write-Host "Solution: $solution"
if (-not $NoOpen) {
    Start-Process (Join-Path $vs2022 'Common7\IDE\devenv.exe') -ArgumentList "`"$solution`""
}
