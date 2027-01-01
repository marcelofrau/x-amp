#Requires -Version 7.0
<#
.SYNOPSIS
    Installs X-Amp on an Xbox in Developer Mode through Xbox Device Portal.
.DESCRIPTION
    Reads XBOX_IP, XBOX_PORT, XBOX_USER and XBOX_PASS from the environment or
    a local .env file. Use -EnvFile to reuse an existing Device Portal setup.
    By default the script installs the app and leaves it ready in Dev Home.
#>
[CmdletBinding()]
param(
    [ValidateSet('Debug', 'Release')]
    [string]$Configuration = 'Release',
    [string]$EnvFile = (Join-Path $PSScriptRoot '..\.env'),
    [string]$XboxIp,
    [ValidateRange(1, 65535)]
    [int]$PortalPort,
    [PSCredential]$Credential,
    [switch]$SkipCertificateCheck,
    [switch]$Build,
    [switch]$NoBump
)

$ErrorActionPreference = 'Stop'
$repoRoot = Split-Path $PSScriptRoot -Parent
$settings = @{}
if ($PSBoundParameters.ContainsKey('EnvFile') -or (Test-Path -LiteralPath $EnvFile)) {
    foreach ($line in Get-Content -LiteralPath $EnvFile) {
        if ($line -match '^\s*(XBOX_IP|XBOX_PORT|XBOX_USER|XBOX_PASS|DEV_PORTAL_USER|DEV_PORTAL_PASS)\s*=\s*(.*)$') {
            $settings[$Matches[1]] = $Matches[2].Trim().Trim('"').Trim("'")
        }
    }
}

if (-not $XboxIp) { $XboxIp = $env:XBOX_IP ?? $settings.XBOX_IP }
if (-not $PortalPort) { $PortalPort = [int]($env:XBOX_PORT ?? $settings.XBOX_PORT ?? 11443) }
if (-not $XboxIp -or $PortalPort -lt 1 -or $PortalPort -gt 65535) {
    throw 'Set XBOX_IP and a valid XBOX_PORT in .env or pass -XboxIp and -PortalPort.'
}
if (-not $Credential) {
    $user = $env:XBOX_USER ?? $settings.XBOX_USER
    $password = $env:XBOX_PASS ?? $settings.XBOX_PASS
    if (-not $user) { $user = $env:DEV_PORTAL_USER ?? $settings.DEV_PORTAL_USER }
    if (-not $password) { $password = $env:DEV_PORTAL_PASS ?? $settings.DEV_PORTAL_PASS }
    if (-not $user -or -not $password) {
        throw 'Set XBOX_USER/XBOX_PASS or pass a Device Portal -Credential.'
    }
    $Credential = [PSCredential]::new($user, (ConvertTo-SecureString $password -AsPlainText -Force))
}

if ($Build) {
    $pkgArgs = @{ Configuration = $Configuration }
    if ($NoBump) { $pkgArgs['NoBump'] = $true }
    & (Join-Path $PSScriptRoot 'package.ps1') @pkgArgs
}
[xml]$manifest = Get-Content -Raw (Join-Path $repoRoot 'X-Amp\Package.appxmanifest')
$identity = $manifest.Package.Identity
$suffix = if ($Configuration -eq 'Debug') { '_Debug' } else { '' }
$name = "X-Amp_$($identity.Version)_x64${suffix}"
$packageDir = Join-Path $repoRoot "AppPackages\$Configuration\${name}_Test"
$package = Get-Item -LiteralPath (Join-Path $packageDir "$name.msix") -ErrorAction SilentlyContinue
if (-not $package) { throw "Missing $name.msix. Run scripts/package.ps1 or use -Build." }
$dependencies = @(Get-ChildItem -LiteralPath (Join-Path $packageDir 'Dependencies\x64') -Filter '*.appx' -File)
if ($dependencies.Count -eq 0) { throw "No x64 framework packages found in $packageDir." }

$base = [UriBuilder]::new('https', $XboxIp, $PortalPort).Uri
$request = @{
    Authentication = 'Basic'
    Credential = $Credential
    SkipCertificateCheck = [bool]$SkipCertificateCheck
    TimeoutSec = 20
}
Write-Host 'Connecting to Xbox Device Portal...'
$null = Invoke-WebRequest -Uri ([uri]::new($base, 'api/os/info')) -SessionVariable portal @request
$csrf = $portal.Cookies.GetCookies($base)['CSRF-Token']
$headers = @{}
if ($csrf) { $headers['X-CSRF-Token'] = $csrf.Value }
$request.WebSession = $portal
$request.Headers = $headers
$login = "$($Credential.UserName):$($Credential.GetNetworkCredential().Password)"
$basic = [Convert]::ToBase64String([Text.Encoding]::UTF8.GetBytes($login))
$curlConfig = "header = `"Authorization: Basic $basic`""
if (-not (Get-Command curl.exe -ErrorAction SilentlyContinue)) {
    throw 'curl.exe is required for Xbox Device Portal package uploads.'
}
$uploadOptions = @()
if ($SkipCertificateCheck) { $uploadOptions += '--insecure' }
if ($csrf) { $uploadOptions += @('-H', "X-CSRF-Token: $($csrf.Value)", '-b', "CSRF-Token=$($csrf.Value)") }

function Install-PortalPackage($file, [switch]$Framework) {
    Write-Host "Installing $($file.Name)..."
    $escapedName = [uri]::EscapeDataString($file.Name)
    $uploadUri = [uri]::new($base, "api/app/packagemanager/package?package=$escapedName")
    # The Xbox portal accepts curl's multipart format. Pass credentials via stdin.
    $form = 'file=@"{0}";filename={1}' -f $file.FullName.Replace('\', '/'), $file.Name
    $result = $curlConfig | curl.exe --config - --silent --show-error --fail-with-body `
        --connect-timeout 10 --max-time 120 @uploadOptions -F $form $uploadUri.AbsoluteUri
    if ($LASTEXITCODE -ne 0) {
        throw "Device Portal could not upload $($file.Name): $result"
    }

    $stateUri = [uri]::new($base, 'api/app/packagemanager/state')
    $deadline = (Get-Date).AddSeconds(90)
    do {
        Start-Sleep -Seconds 1
        $response = Invoke-WebRequest -Uri $stateUri @request
        if ($response.StatusCode -eq 200) {
            if (-not $response.Content) { return }
            $state = $response.Content | ConvertFrom-Json
            if ($state.Success -eq $true) { return }
            # Dev Home can hold an installed framework open, or have a newer version.
            if ($Framework -and ($state.Code -in -2147009278, -2147009274 -or
                $state.Reason -match '0x80073D02|0x80073D06')) { return }
            throw "Device Portal could not install $($file.Name): $($response.Content)"
        }
        if ($response.StatusCode -ne 204) {
            throw "Unexpected Device Portal install status: HTTP $($response.StatusCode)."
        }
    } while ((Get-Date) -lt $deadline)
    throw "Timed out waiting for $($file.Name) to install."
}

foreach ($dependency in $dependencies) { Install-PortalPackage $dependency -Framework }
Install-PortalPackage $package

$packages = Invoke-RestMethod -Uri ([uri]::new($base, 'api/app/packagemanager/packages')) @request
$installed = $packages.InstalledPackages | Where-Object {
    $_.PackageFullName -like "$($identity.Name)_$($identity.Version)_x64__*"
} | Select-Object -First 1
if (-not $installed) { throw "X-Amp $($identity.Version) was not listed after installation." }
Write-Host "Installed: $($installed.PackageFullName)" -ForegroundColor Green
Write-Host 'Open X-Amp from its tile in Xbox Dev Home.'
