@echo off
rem Starts the packaged standalone server on the round map. Usage: Tools\start-server.bat [port]   (7777 if left out)
rem Build it first with Tools\package-server.bat. Players join with: Flatline.exe -FlatlineJoin=<ip>:<port>
setlocal
set PORT=%1
if "%PORT%"=="" set PORT=7777
set SERVER=%~dp0..\Saved\Packages\Development\WindowsServer\Flatline\Binaries\Win64\FlatlineServer.exe
if not exist "%SERVER%" echo No packaged server yet: run Tools\package-server.bat first. & exit /b 1
"%SERVER%" -log -port=%PORT%
