#Requires -Version 5.1
<#
.SYNOPSIS
    Monitor serial output from the ESP32 device.
.DESCRIPTION
    Activates the ESP-IDF environment and runs `idf.py -p PORT monitor`.
    Must be executed from the project `software` directory.
    Press Ctrl+] to exit monitor.
.PARAMETER Port
    Serial port for the device (e.g., COM13).
#>

param(
    [Parameter(Mandatory = $true)]
    [string]$Port
)

$ErrorActionPreference = "Stop"

. "$PSScriptRoot\common.ps1"

$projectRoot = Resolve-ProjectRoot
Set-Location $projectRoot
Initialize-EspIdfEnvironment -ProjectRoot $projectRoot

Write-Host "Starting monitor on port $Port ..." -ForegroundColor Cyan
Write-Host "Press Ctrl+] to exit monitor." -ForegroundColor Yellow
idf.py -p $Port monitor

if ($LASTEXITCODE -ne 0)
{
    Write-Error "Monitor exited with code $LASTEXITCODE"
    exit $LASTEXITCODE
}
