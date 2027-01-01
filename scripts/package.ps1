[CmdletBinding()]
param(
    [ValidateSet('Debug', 'Release')]
    [string]$Configuration = 'Release',

    [ValidateSet('x64')]
    [string]$Platform = 'x64',

    [switch]$NoBump,

    [ValidateRange(1, 50)]
    [int]$Keep = 3
)

$ErrorActionPreference = 'Stop'
& (Join-Path $PSScriptRoot 'fetch-ffmpeg.ps1')
. (Join-Path $PSScriptRoot 'common.ps1')
Initialize-XAmpToolchain

$previousBuildNumber = Get-XAmpBuildNumber
$bump = -not $NoBump -and -not $env:GITHUB_ACTIONS
$succeeded = $false

try {
    if ($bump) { & (Join-Path $PSScriptRoot 'bump-build.ps1') }

    Initialize-XAmpSolution

    [xml]$manifest = Get-Content -Raw (Join-Path $repoRoot 'X-Amp\Package.appxmanifest')
    $publisher = $manifest.Package.Identity.Publisher
    $version = $manifest.Package.Identity.Version
    $certificate = Get-ChildItem Cert:\CurrentUser\My -CodeSigningCert |
        Where-Object { $_.Subject -eq $publisher -and $_.HasPrivateKey -and $_.NotAfter -gt (Get-Date) } |
        Sort-Object NotAfter -Descending | Select-Object -First 1
    if (-not $certificate) {
        $certificate = New-SelfSignedCertificate -Type CodeSigningCert -Subject $publisher `
            -FriendlyName 'X-Amp local development signing' -CertStoreLocation 'Cert:\CurrentUser\My'
    }

    $output = Join-Path $repoRoot "AppPackages\$Configuration"
    $outputProperty = $output.Replace('\', '/') + '/'
    Write-Host "Packaging X-Amp $version ($Configuration|$Platform)..."
    & cmake --build $appBuild --config $Configuration --target X-Amp -- /m `
        "/p:AppxPackageDir=$outputProperty" /p:GenerateAppxPackageOnBuild=true `
        /p:UapAppxPackageBuildMode=SideloadOnly /p:AppxBundle=Never `
        /p:AppxPackageSigningEnabled=true "/p:PackageCertificateThumbprint=$($certificate.Thumbprint)"
    if ($LASTEXITCODE -ne 0) { throw "UWP packaging failed ($LASTEXITCODE)." }

    $suffix = if ($Configuration -eq 'Debug') { '_Debug' } else { '' }
    $name = "X-Amp_${version}_${Platform}${suffix}"
    $package = Get-Item -LiteralPath (Join-Path $output "${name}_Test\$name.msix")
    $dependencyDir = Join-Path $package.DirectoryName 'Dependencies'
    $x64Dependencies = Join-Path $dependencyDir $Platform
    if (-not (Get-ChildItem -LiteralPath $x64Dependencies -Filter '*.appx' -File -ErrorAction SilentlyContinue)) {
        throw "No $Platform framework packages found in $x64Dependencies."
    }

    $publicCert = Join-Path $package.DirectoryName "$name.cer"
    Export-Certificate -Cert $certificate -FilePath $publicCert -Force | Out-Null
    $zip = Join-Path $repoRoot "AppPackages\$name.zip"
    # Keep Dependencies/x64 intact for installs from an extracted archive.
    Compress-Archive -LiteralPath $package.FullName, $publicCert, $dependencyDir -DestinationPath $zip -Force
    $succeeded = $true

    Invoke-XAmpArtifactCleanup -Configuration $Configuration -Platform $Platform -CurrentVersion $version -Keep $Keep

    Write-Host "Package: $($package.FullName)"
    Write-Host "Archive: $zip"
} finally {
    if ($bump -and -not $succeeded) {
        $restored = Set-XAmpVersion -BuildNumber $previousBuildNumber
        Write-Host "Packaging failed; build number restored to $previousBuildNumber (version $restored)" -ForegroundColor Yellow
    }
}
