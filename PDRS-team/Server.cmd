@echo off
setlocal
cd /d "%~dp0"
powershell.exe -NoProfile -File "%~dp0Host.ps1" -Local
if errorlevel 1 (echo Check the server logs and the Tactical Flava mod. & pause & exit /b 1)
exit /b 0
