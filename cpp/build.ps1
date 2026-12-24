# Build script for Windows PowerShell (requires g++ in PATH)
$ErrorActionPreference = "Stop"

$scriptDir = Split-Path -Parent $MyInvocation.MyCommand.Path
Set-Location $scriptDir

New-Item -ItemType Directory -Path "build" -Force | Out-Null

$coreSrcs = @("src/core.cpp", "src/preprocess.cpp", "src/greedy.cpp", "src/local_search.cpp")
$flags = @("-std=c++17", "-O2", "-Wall", "-Wextra", "-Iinclude")

Write-Host "[1] Compiling build/warehouse_cli.exe ..." -ForegroundColor Cyan
& g++ @flags @coreSrcs src/main.cpp -o build/warehouse_cli.exe
if ($LASTEXITCODE -ne 0) { exit $LASTEXITCODE }

Write-Host "[2] Compiling build/test_suite.exe ..." -ForegroundColor Cyan
& g++ @flags @coreSrcs tests/test_suite.cpp -o build/test_suite.exe
if ($LASTEXITCODE -ne 0) { exit $LASTEXITCODE }

if ((Test-Path "src/alns.cpp") -and (Test-Path "src/alns_cli.cpp")) {
    Write-Host "[3] Compiling build/alns_cli.exe ..." -ForegroundColor Cyan
    & g++ @flags @coreSrcs src/alns.cpp src/alns_cli.cpp -o build/alns_cli.exe
    if ($LASTEXITCODE -ne 0) { exit $LASTEXITCODE }
}

if ((Test-Path "src/alns.cpp") -and (Test-Path "tests/alns_test.cpp")) {
    Write-Host "[4] Compiling build/alns_test.exe ..." -ForegroundColor Cyan
    & g++ @flags @coreSrcs src/alns.cpp tests/alns_test.cpp -o build/alns_test.exe
    if ($LASTEXITCODE -ne 0) { exit $LASTEXITCODE }
}

Write-Host "Build succeeded!" -ForegroundColor Green
