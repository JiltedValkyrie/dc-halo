@echo off
rem Fetch public build/reference repos only. No BIOS or Halo game files are downloaded.
powershell -NoProfile -ExecutionPolicy Bypass -File "%~dp0tools\setup-repos.ps1"
if errorlevel 1 pause
