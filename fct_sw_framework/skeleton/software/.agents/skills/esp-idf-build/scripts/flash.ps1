#Requires -Version 5.1
<#
.SYNOPSIS
    Flash the ESP32 device using ESP-IDF.
.DESCRIPTION
    Activates the ESP-IDF environment and runs `idf.py -p PORT flash`.
    Must be executed from the project `software` directory.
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

Write-Host "Flashing to port $Port ..." -ForegroundColor Cyan
idf.py -p $Port flash

if ($LASTEXITCODE -ne 0)
{
    Write-Error "Flash failed with exit code $LASTEXITCODE"
    exit $LASTEXITCODE
}

Write-Host "Flash completed successfully." -ForegroundColor Green
