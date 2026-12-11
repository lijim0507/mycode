@echo off
powershell -ExecutionPolicy Bypass -File "%~dp0build-flash-monitor.ps1" %*
