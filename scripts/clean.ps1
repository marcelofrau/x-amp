param(
    [switch]$Deep
)

Write-Host "Cleaning X-Amp build artifacts..." -ForegroundColor Cyan

$paths = @(
    "X-Amp\bin",
    "X-Amp\obj",
    "AppPackages",
    "x64",
    "x86",
    "ARM"
)

foreach ($path in $paths) {
    if (Test-Path $path) {
        Remove-Item -Path $path -Recurse -Force
        Write-Host "  Removed: $path" -ForegroundColor Gray
    }
}

if ($Deep) {
    Write-Host "Deep clean: removing packages and logs..." -ForegroundColor Yellow
    
    $deepPaths = @(
        "X-Amp\packages",
        "packages",
        "logs"
    )
    
    foreach ($path in $deepPaths) {
        if (Test-Path $path) {
            Remove-Item -Path $path -Recurse -Force
            Write-Host "  Removed: $path" -ForegroundColor Gray
        }
    }
}

Write-Host "Clean complete!" -ForegroundColor Green
