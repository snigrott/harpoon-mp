@echo off
rem Double-click or run from a terminal. Starts build_and_run.ps1 without
rem changing the PowerShell execution policy of this computer.
powershell -NoProfile -ExecutionPolicy Bypass -File "%~dp0build_and_run.ps1" %*
set HARPOON_EXIT=%ERRORLEVEL%
if not "%HARPOON_EXIT%"=="0" pause
exit /b %HARPOON_EXIT%
