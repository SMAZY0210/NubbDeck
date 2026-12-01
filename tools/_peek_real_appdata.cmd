@echo off
rem Run this by double-clicking it (not from Claude).
rem 1. Copies sounds that only reached Claude's redirected copy of the app folder back into the
rem    real one (files already in the real folder are left alone).
rem 2. Copies the PC app's real log and settings next to this file, so Claude can read them.
set REAL=%APPDATA%\StreamdeckV2
set VIRT=%LOCALAPPDATA%\Packages\Claude_pzs8sxrjxfjjc\LocalCache\Roaming\StreamdeckV2
set OUT=%~dp0_real_appdata
if not exist "%OUT%" mkdir "%OUT%"
if exist "%VIRT%\sounds" robocopy "%VIRT%\sounds" "%REAL%\sounds" /E /XC /XN /XO /NJH /NJS /NDL > "%OUT%\copied_sounds.txt"
copy /y "%REAL%\companion.log" "%OUT%\companion.log" >nul
copy /y "%REAL%\settings.json" "%OUT%\settings.json" >nul
dir /s /b "%REAL%\sounds" > "%OUT%\sounds.txt"
echo done > "%OUT%\done.txt"
echo Done. You can close this window.
pause
