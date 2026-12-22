@echo off
setlocal
if not defined DAYZ_CLIENT set "DAYZ_CLIENT=C:\Program Files (x86)\Steam\steamapps\common\DayZ"
cd /d "%DAYZ_CLIENT%" || goto fail
set "PDRS_MOD=%~dp0@PDRS-team"
set "TF_MOD=%~dp02646817942"
if not exist "%TF_MOD%\meta.cpp" for %%D in ("%DAYZ_CLIENT%\..\..\workshop\content\221100\2646817942") do set "TF_MOD=%%~fD"
if not exist "%PDRS_MOD%\Addons\PDRS-team.pbo" goto fail
if not exist "%PDRS_MOD%\Addons\PDRS-team.pbo.PDRSTeam05.bisign" goto fail
if not exist "%TF_MOD%\meta.cpp" goto missingtf
for %%F in (armor_a clothing_a grenades_a optic_a script_a weapon_a weapon_b weapon_c) do if not exist "%TF_MOD%\addons\%%F.pbo" goto missingtf
echo Mods: "%TF_MOD%;%PDRS_MOD%"
if /I "%~1"=="check" exit /b 0
DayZ_BE.exe 0 1 1 -exe DayZ_x64.exe "-name=[BR] Kirya Vafeln'ii" "-mod=%TF_MOD%;%PDRS_MOD%" -connect=127.0.0.1:2302:2305 -password=balota
if not errorlevel 1 exit /b 0
goto fail
:missingtf
echo Subscribe to Tactical Flava ^(Steam Workshop 2646817942^) and wait for download.
:fail
echo Check DayZ installation, signed PDRS-team mod, and game log.
pause
exit /b 1
