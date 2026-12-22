@echo off
setlocal
cd /d "%~dp0"
tasklist /FI "IMAGENAME eq steam.exe" | find /I "steam.exe" >nul || (echo Start Steam first. & pause & exit /b 1)
powershell.exe -NoProfile -Command "if(Get-Process DayZServer_x64,DayZ_x64 -ErrorAction SilentlyContinue){Write-Host 'DayZ or server is already running.';exit 1}; $since=Get-Date; Start-Process -FilePath '.\Server.cmd' -WindowStyle Normal; for($i=0;$i -lt 240;$i++){Start-Sleep 1; $f=Get-Item '.\profiles\tvt.ready' -ErrorAction SilentlyContinue; if($f -and $f.LastWriteTime -ge $since -and (Get-Process DayZServer_x64 -ErrorAction SilentlyContinue)){Start-Sleep 3;exit 0}};Write-Host 'Server timeout. Check Server.cmd window.';exit 1"
if errorlevel 1 (pause & exit /b 1)
call "%~dp0Join.cmd" "%~1"
