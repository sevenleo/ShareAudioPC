@echo off
setlocal
if /I "%~1"=="--help" goto :help
if /I "%~1"=="-h" goto :help
powershell.exe -NoProfile -ExecutionPolicy Bypass -File "%~dp0build.ps1" %*
exit /b %errorlevel%

:help
echo Usage: build.bat [release^|debug] ^(default: release^)
exit /b 0
