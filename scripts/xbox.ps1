<#
.SYNOPSIS
    Queries and controls X-Amp UWP on an Xbox in Dev Mode via Device Portal (:11443).
.DESCRIPTION
    Reads XBOX_IP, XBOX_PORT (default 11443), XBOX_USER, and XBOX_PASS from .env
    at the repo root, or accepts parameters directly.
.EXAMPLE
    pwsh -NoProfile -File scripts/xbox.ps1 status
    pwsh -NoProfile -File scripts/xbox.ps1 launch
    pwsh -NoProfile -File scripts/xbox.ps1 stop
    pwsh -NoProfile -File scripts/xbox.ps1 logs -Lines 100
    pwsh -NoProfile -File scripts/xbox.ps1 screenshot -Out shot.png
    pwsh -NoProfile -Command "./scripts/xbox.ps1 key -Vk 115,40"   # virtual keys, one per frame
#>
[CmdletBinding()]
param(
    [Parameter(Position = 0)]
    [ValidateSet('status', 'logs', 'launch', 'stop', 'uninstall', 'screenshot', 'key')]
    [string]$Action = 'status',
    [int]$Lines = 150,
    [string]$File = 'xamp.log',
    [string]$Out = '',
    [int[]]$Vk = @(),
    [switch]$List,
    [string]$XboxIp = $env:XBOX_IP,
    [int]$PortalPort = 11443,
    [string]$User = $env:XBOX_USER,
    [string]$Pass = $env:XBOX_PASS
)

$ErrorActionPreference = 'Stop'
Set-StrictMode -Version Latest

$pkgName = 'X-Amp.Xbox'
$exeName = 'X-Amp.exe'

$root = Split-Path $PSScriptRoot -Parent
$envFile = Join-Path $root '.env'
if (Test-Path -LiteralPath $envFile) {
    foreach ($line in Get-Content -LiteralPath $envFile) {
        if ($line -match '^\s*([^#=]+?)\s*=\s*(.*)\s*$') {
            $k = $Matches[1].Trim()
            $v = $Matches[2].Trim().Trim('"').Trim("'")
            if ($k -eq 'XBOX_IP' -and -not $XboxIp) { $XboxIp = $v }
            if ($k -eq 'XBOX_PORT' -and $v -and -not $PSBoundParameters.ContainsKey('PortalPort')) { $PortalPort = [int]$v }
            if (($k -eq 'XBOX_USER' -or $k -eq 'DEV_PORTAL_USER') -and -not $User) { $User = $v }
            if (($k -eq 'XBOX_PASS' -or $k -eq 'DEV_PORTAL_PASS') -and -not $Pass) { $Pass = $v }
        }
    }
}
if (-not $XboxIp) { throw 'Provide -XboxIp or set XBOX_IP in .env.' }

$base = "https://${XboxIp}:${PortalPort}"
$auth = if ($User) { @('-u', "${User}:${Pass}") } else { @() }

function Get-CsrfArgs {
    $hdr = (& curl.exe -s -k --connect-timeout 10 @auth -D - -o NUL "$base/api/os/info") -join "`n"
    if ($hdr -notmatch 'HTTP/[\d.]+\s+200') {
        throw "Failed to reach Device Portal at $base."
    }
    if ($hdr -match 'CSRF-Token=([^;\r\n]+)') {
        return @('-H', "X-CSRF-Token: $($Matches[1])", '-H', "Cookie: CSRF-Token=$($Matches[1])")
    }
    return @()
}

function Get-AppPackage {
    $json = ((& curl.exe -s -k --connect-timeout 10 @auth "$base/api/app/packagemanager/packages") -join "`n") | ConvertFrom-Json
    return $json.InstalledPackages | Where-Object {
        ($null -ne $_.PSObject.Properties['PackageFullName'] -and $_.PackageFullName -like "${pkgName}_*") -or
        ($null -ne $_.PSObject.Properties['PackageFamilyName'] -and $_.PackageFamilyName -like "${pkgName}*")
    } | Select-Object -First 1
}

switch ($Action) {
    'status' {
        $os = ((& curl.exe -s -k --connect-timeout 10 @auth "$base/api/os/info") -join "`n") | ConvertFrom-Json
        Write-Host "=== Xbox ($base) ===" -ForegroundColor Cyan
        Write-Host "  Device : $($os.ComputerName)"
        Write-Host "  OS     : $($os.OsEdition) $($os.OsVersion)"

        $pkg = Get-AppPackage
        Write-Host "`n=== X-Amp Package ===" -ForegroundColor Cyan
        if ($pkg) {
            Write-Host "  FullName : $($pkg.PackageFullName)" -ForegroundColor Green
            Write-Host "  AppId    : $($pkg.PackageRelativeId)"
        } else {
            Write-Host "  Not installed." -ForegroundColor Yellow
        }

        Write-Host "`n=== Process ===" -ForegroundColor Cyan
        $procs = (((& curl.exe -s -k --connect-timeout 10 @auth "$base/api/resourcemanager/processes") -join "`n") | ConvertFrom-Json).Processes
        $running = @($procs | Where-Object {
            ($null -ne $_.PSObject.Properties['PackageFullName'] -and $_.PackageFullName -like "${pkgName}_*") -or
            ($null -ne $_.PSObject.Properties['ImageName'] -and $_.ImageName -eq $exeName)
        })
        if ($running.Count -gt 0) {
            foreach ($p in $running) {
                $wsBytes = if ($null -ne $p.PSObject.Properties['WorkingSetSize']) { $p.WorkingSetSize }
                           elseif ($null -ne $p.PSObject.Properties['WorkingSet']) { $p.WorkingSet }
                           else { 0 }
                Write-Host ("  RUNNING PID={0} Image={1} WS={2:F1}MB" -f $p.ProcessId, $p.ImageName, ($wsBytes / 1MB)) -ForegroundColor Green
            }
        } else {
            Write-Host "  Not running." -ForegroundColor DarkGray
        }
    }

    'logs' {
        $pkg = Get-AppPackage
        if (-not $pkg) { throw "$pkgName is not installed on the console." }
        $pfnEnc = [Uri]::EscapeDataString($pkg.PackageFullName)
        $pathEnc = [Uri]::EscapeDataString('\LocalState\logs')

        if ($List) {
            $url = "$base/api/filesystem/apps/files?knownfolderid=LocalAppData&packagefullname=$pfnEnc&path=$pathEnc"
            $res = ((& curl.exe -s -k @auth $url) -join "`n") | ConvertFrom-Json
            foreach ($item in $res.Items) {
                Write-Host ("  {0,-32} {1,8:F1} KB" -f $item.Name, ($item.FileSize / 1KB))
            }
            break
        }

        $fileEnc = [Uri]::EscapeDataString($File)
        $url = "$base/api/filesystem/apps/file?knownfolderid=LocalAppData&filename=$fileEnc&packagefullname=$pfnEnc&path=$pathEnc"
        if ($Out) {
            $dir = Split-Path -Parent $Out
            if ($dir) { New-Item -ItemType Directory -Path $dir -Force | Out-Null }
            $code = & curl.exe -s -k -w '%{http_code}' @auth -o $Out $url
            if ($code -ne '200') { throw "Failed to download $File (HTTP $code)" }
            Write-Host "Saved $File -> $Out" -ForegroundColor Green
        } else {
            $tmp = [IO.Path]::GetTempFileName()
            try {
                $code = & curl.exe -s -k -w '%{http_code}' @auth -o $tmp $url
                if ($code -ne '200') { throw "Failed to download $File (HTTP $code)." }
                Get-Content -Path $tmp -Tail $Lines
            } finally {
                Remove-Item -LiteralPath $tmp -Force -ErrorAction SilentlyContinue
            }
        }
    }

    'launch' {
        $pkg = Get-AppPackage
        if (-not $pkg) { throw "$pkgName is not installed on the console." }
        $csrfArgs = Get-CsrfArgs
        $appId = [Uri]::EscapeDataString([Convert]::ToBase64String([Text.Encoding]::UTF8.GetBytes($pkg.PackageRelativeId)))
        $pfn = [Uri]::EscapeDataString([Convert]::ToBase64String([Text.Encoding]::UTF8.GetBytes($pkg.PackageFullName)))
        $out = (& curl.exe -s -k -w "`nHTTP_CODE:%{http_code}" @auth @csrfArgs -H 'Content-Length: 0' -X POST "$base/api/taskmanager/app?appid=$appId&package=$pfn") -join "`n"
        if ($out -notmatch 'HTTP_CODE:20[024]') { throw "Launch failed: $($out.Trim())" }
        Write-Host "Launched: $($pkg.PackageFullName)" -ForegroundColor Green
    }

    'screenshot' {
        if (-not $Out) { throw 'Provide -Out <file.png>.' }
        $code = & curl.exe -s -k -w '%{http_code}' @auth -o $Out "$base/ext/screenshot?download=true&hdr=false"
        if ($code -ne '200') { throw "Screenshot failed (HTTP $code)." }
        Write-Host "Saved screenshot -> $Out" -ForegroundColor Green
    }

    'key' {
        foreach ($code in $Vk) {
            & curl.exe -s -X POST -H 'X-XAmp-Control: 1' "http://${XboxIp}:8765/key?vk=$code" | Out-Null
            if ($LASTEXITCODE -ne 0) { throw 'X-Amp probe server is not reachable.' }
        }
    }

    'stop' {
        $pkg = Get-AppPackage
        if (-not $pkg) { throw "$pkgName is not installed on the console." }
        $csrfArgs = Get-CsrfArgs
        $pfn = [Uri]::EscapeDataString([Convert]::ToBase64String([Text.Encoding]::UTF8.GetBytes($pkg.PackageFullName)))
        & curl.exe -s -k @auth @csrfArgs -X DELETE "$base/api/taskmanager/app?package=$pfn" | Out-Null
        Write-Host "Stopped: $($pkg.PackageFullName)" -ForegroundColor Green
    }

    'uninstall' {
        $pkg = Get-AppPackage
        if (-not $pkg) { Write-Host "$pkgName is not installed." -ForegroundColor Yellow; break }
        $csrfArgs = Get-CsrfArgs
        $pfn = [Uri]::EscapeDataString($pkg.PackageFullName)
        $out = (& curl.exe -s -k -w "`nHTTP_CODE:%{http_code}" @auth @csrfArgs -X DELETE "$base/api/app/packagemanager/package?package=$pfn") -join "`n"
        if ($out -notmatch 'HTTP_CODE:20[024]') { throw "Uninstall failed: $out" }
        Write-Host "Uninstalled: $($pkg.PackageFullName)" -ForegroundColor Green
    }
}
