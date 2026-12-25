@echo off
rem Rebuilds the greybox level /Game/Maps/Range from make_range.py.
"C:\Users\pragos\Epic Games\UE_5.8\Engine\Binaries\Win64\UnrealEditor-Cmd.exe" "%~dp0..\Flatline.uproject" -ExecutePythonScript="%~dp0make_range.py" -unattended -nullrhi -nosplash -nosound -stdout -FullStdOutLogOutput
