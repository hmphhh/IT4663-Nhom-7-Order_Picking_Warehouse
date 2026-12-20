# Build script for Windows PowerShell (requires g++ in PATH)
$ErrorActionPreference = "Stop"

$scriptDir = Split-Path -Parent $MyInvocation.MyCommand.Path
Set-Location $scriptDir

$coreSrcs = @("src/core.cpp", "src/preprocess.cpp", "src/greedy.cpp", "src/local_search.cpp")
$flags = @("-std=c++17", "-O2", "-Wall", "-Wextra", "-Iinclude")

Write-Host "[1] Compiling warehouse_cli.exe ..." -ForegroundColor Cyan
& g++ @flags @coreSrcs src/main.cpp -o warehouse_cli.exe

Write-Host "[2] Compiling test_suite.exe ..." -ForegroundColor Cyan
& g++ @flags @coreSrcs tests/test_suite.cpp -o test_suite.exe

if ((Test-Path "src/alns.cpp") -and (Test-Path "src/alns_cli.cpp")) {
    Write-Host "[3] Compiling alns_cli.exe ..." -ForegroundColor Cyan
    & g++ @flags @coreSrcs src/alns.cpp src/alns_cli.cpp -o alns_cli.exe
}

if ((Test-Path "src/alns.cpp") -and (Test-Path "tests/alns_test.cpp")) {
    Write-Host "[4] Compiling alns_test.exe ..." -ForegroundColor Cyan
    & g++ @flags @coreSrcs src/alns.cpp tests/alns_test.cpp -o alns_test.exe
}

Write-Host "Build succeeded!" -ForegroundColor Green
