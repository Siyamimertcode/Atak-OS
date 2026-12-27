@echo off
cd /d "%~dp0"
wsl.exe -d Ubuntu --exec bash run-uefi.sh
if errorlevel 1 pause
