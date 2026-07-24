# Pre-build script: Auto-increments build counter and updates version files

$ErrorActionPreference = "Stop"

$versionProps = [xml](Get-Content "version.props")
$major = $versionProps.Project.PropertyGroup.Major
$minor = $versionProps.Project.PropertyGroup.Minor
$patch = $versionProps.Project.PropertyGroup.Patch

$buildCounterPath = "build_counter.txt"
$versionTxtPath = "version.txt"
$manifestPath = "X-Amp\Package.appxmanifest"

# Read and increment build counter
$buildCounter = 1
if (Test-Path $buildCounterPath) {
    $buildCounter = [int](Get-Content $buildCounterPath)
}
$buildCounter++
Set-Content -Path $buildCounterPath -Value $buildCounter

# Write version.txt
$version = "$major.$minor.$patch.$buildCounter"
Set-Content -Path $versionTxtPath -Value $version

Write-Host "Version: $version (build $buildCounter)"

# Update Package.appxmanifest if it exists
if (Test-Path $manifestPath) {
    $manifest = [xml](Get-Content $manifestPath)
    $ns = New-Object System.Xml.XmlNamespaceManager($manifest.NameTable)
    $ns.AddNamespace("uap", "http://schemas.microsoft.com/appx/manifest/foundation/windows10")
    
    $identity = $manifest.SelectSingleNode("//uap:Identity", $ns)
    if ($identity) {
        $identity.SetAttribute("Version", $version)
        $manifest.Save($manifestPath)
        Write-Host "Updated Package.appxmanifest"
    }
}
