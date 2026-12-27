@echo off
setlocal
cd /d "%~dp0"
where py.exe >nul 2>&1
if not errorlevel 1 (
    py -3 launch_windows.pyw
) else (
    python launch_windows.pyw
)
if errorlevel 1 (
    echo Atak OS baslatilamadi. Python 3.11+ ve QEMU x64 kurulumunu kontrol edin.
    pause
    exit /b 1
)
