@echo off
rem Packages the standalone server into Saved\Packages. Needs the source-built engine (C:\UE584, or set FLATLINE_ENGINE).
rem Usage: Tools\package-server.bat [Win64 or Linux] [Development or Shipping]
setlocal
set PLATFORM=%1
if "%PLATFORM%"=="" set PLATFORM=Win64
set CONFIG=%2
if "%CONFIG%"=="" set CONFIG=Development
if "%FLATLINE_ENGINE%"=="" set FLATLINE_ENGINE=C:\UE584
if "%LINUX_MULTIARCH_ROOT%"=="" set LINUX_MULTIARCH_ROOT=C:\UnrealToolchains\v26_clang-20.1.8-rockylinux8\
rem The build refreshes these copies by timestamp only, and an outdated table stops the game at the first soldier.
if exist "%~dp0..\Content\MedicalData" rmdir /s /q "%~dp0..\Content\MedicalData"
call "%FLATLINE_ENGINE%\Engine\Build\BatchFiles\RunUAT.bat" BuildCookRun -project="%~dp0..\Flatline.uproject" -server -noclient -serverplatform=%PLATFORM% -serverconfig=%CONFIG% -build -cook -stage -pak -archive -archivedirectory="%~dp0..\Saved\Packages\%CONFIG%" -unattended -noP4 -utf8output
exit /b %ERRORLEVEL%
