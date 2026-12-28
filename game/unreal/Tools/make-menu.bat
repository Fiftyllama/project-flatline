@echo off
rem Rebuilds the main menu's backdrop /Game/Maps/Menu from make_menu.py.
"C:\Users\pragos\Epic Games\UE_5.8\Engine\Binaries\Win64\UnrealEditor-Cmd.exe" "%~dp0..\Flatline.uproject" -ExecutePythonScript="%~dp0make_menu.py" -unattended -nullrhi -nosplash -nosound -stdout -FullStdOutLogOutput
