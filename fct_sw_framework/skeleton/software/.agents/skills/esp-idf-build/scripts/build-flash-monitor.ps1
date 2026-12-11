#Requires -Version 5.1
<#
.SYNOPSIS
    Build, flash, and optionally monitor the ESP32 device.
.DESCRIPTION
    Activates the ESP-IDF environment and runs build, flash, and optionally monitor in sequence.
    Must be executed from the project `software` directory.
.PARAMETER Port
    Serial port for the device (e.g., COM13).
.PARAMETER FullClean
    Run fullclean before build.
.PARAMETER NoMonitor
    Skip monitor step after flashing.
#>

param(
    [Parameter(Mandatory = $true)]
    [string]$Port,

    [switch]$FullClean,

    [switch]$NoMonitor
)

$ErrorActionPreference = "Stop"

. "$PSScriptRoot\common.ps1"

$projectRoot = Resolve-ProjectRoot
Set-Location $projectRoot
Initialize-EspIdfEnvironment -ProjectRoot $projectRoot

# Build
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

# Flash
Write-Host "Flashing to port $Port ..." -ForegroundColor Cyan
idf.py -p $Port flash
if ($LASTEXITCODE -ne 0)
{
    Write-Error "Flash failed with exit code $LASTEXITCODE"
    exit $LASTEXITCODE
}
Write-Host "Flash completed successfully." -ForegroundColor Green

# Monitor
if (-not $NoMonitor)
{
    Write-Host "Starting monitor on port $Port ..." -ForegroundColor Cyan
    Write-Host "Press Ctrl+] to exit monitor." -ForegroundColor Yellow
    idf.py -p $Port monitor
}
