@echo off
cd /d "%~dp0"
wsl.exe -d Ubuntu --exec bash run-uefi.sh --persistent
if errorlevel 1 pause
