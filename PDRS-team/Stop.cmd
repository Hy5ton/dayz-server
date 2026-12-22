@echo off
cd /d "%~dp0"
powershell.exe -NoProfile -File "%~dp0Stop.ps1"
pause
