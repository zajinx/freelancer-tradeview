@echo off
setlocal
cd /d "%~dp0"
if not exist "%~dp0scripts\install.ps1" goto unpack
if not exist "%~dp0dist\TradeView.dll" goto unpack
powershell.exe -NoProfile -ExecutionPolicy Bypass -File "%~dp0scripts\install.ps1" -Uninstall %*
set result=%errorlevel%
:end
if not "%TV_NOPAUSE%"=="1" pause
exit /b %result%

:unpack
echo Unpack the whole archive first. Then start this file again, in the folder you unpacked it to.
echo Nothing was changed.
set result=1
goto end
