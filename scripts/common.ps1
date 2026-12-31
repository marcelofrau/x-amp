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
