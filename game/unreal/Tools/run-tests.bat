@echo off
rem Runs the Flatline automation tests headless (no GPU, no window). Usage: Tools\run-tests.bat [TestFilter]
rem The editor exits 0 even when tests fail, so the result is read from its log.
setlocal
set FILTER=%1
if "%FILTER%"=="" set FILTER=Flatline
set LOG=%~dp0..\Saved\Logs\FlatlineTests.log
if exist "%LOG%" del "%LOG%"
"C:\Users\pragos\Epic Games\UE_5.8\Engine\Binaries\Win64\UnrealEditor-Cmd.exe" "%~dp0..\Flatline.uproject" -ExecCmds="Automation RunTests %FILTER%" -TestExit="Automation Test Queue Empty" -unattended -nullrhi -nosplash -nosound -NoP4 -stdout -FullStdOutLogOutput -abslog="%LOG%"
if errorlevel 1 exit /b 1
findstr /C:"Result={Success}" "%LOG%" >nul || (echo TESTS FAILED: nothing passed & exit /b 1)
findstr /C:"Result={Fail}" "%LOG%" && (echo TESTS FAILED & exit /b 1)
echo ALL TESTS PASSED
exit /b 0
