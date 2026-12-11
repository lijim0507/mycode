#Requires -Version 5.1
<#
.SYNOPSIS
    Build the ESP32 project using ESP-IDF.
.DESCRIPTION
    Activates the ESP-IDF environment and runs `idf.py build`.
    Must be executed from the project `software` directory.
#>

param(
    [switch]$FullClean
)

$ErrorActionPreference = "Stop"

. "$PSScriptRoot\common.ps1"

$projectRoot = Resolve-ProjectRoot
Set-Location $projectRoot
Initialize-EspIdfEnvironment -ProjectRoot $projectRoot
# ESP-IDF profile may reconstruct shell-related variables; clear MSYS marker immediately before idf.py.
Remove-Item Env:MSYSTEM -ErrorAction SilentlyContinue

if ($FullClean)
{
    Write-Host "Running fullclean..." -ForegroundColor Cyan
    idf.py fullclean
}

Write-Host "Building project..." -ForegroundColor Cyan
idf.py build

if ($LASTEXITCODE -ne 0)
{
    Write-Error "Build failed with exit code $LASTEXITCODE"
    exit $LASTEXITCODE
}

Write-Host "Build completed successfully." -ForegroundColor Green
