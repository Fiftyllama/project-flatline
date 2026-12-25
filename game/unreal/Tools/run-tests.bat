@echo off
rem Runs the Flatline automation tests headless (no GPU, no window). Usage: Tools\run-tests.bat [TestFilter]
set FILTER=%1
if "%FILTER%"=="" set FILTER=Flatline
"C:\Users\pragos\Epic Games\UE_5.8\Engine\Binaries\Win64\UnrealEditor-Cmd.exe" "%~dp0..\Flatline.uproject" -ExecCmds="Automation RunTests %FILTER%" -TestExit="Automation Test Queue Empty" -unattended -nullrhi -nosplash -nosound -NoP4 -stdout -FullStdOutLogOutput -ReportExportPath="%~dp0..\Saved\TestReport"
exit /b %ERRORLEVEL%
