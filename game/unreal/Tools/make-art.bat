@echo off
rem Rebuilds the retro look in /Game/Art: textures from Art\tiles.py, models from Art\models.py. Needs Python with numpy and Pillow.
python3 "%~dp0..\Art\tiles.py" || exit /b 1
python3 "%~dp0..\Art\models.py" || exit /b 1
"C:\Users\pragos\Epic Games\UE_5.8\Engine\Binaries\Win64\UnrealEditor-Cmd.exe" "%~dp0..\Flatline.uproject" -ExecutePythonScript="%~dp0import_art.py" -unattended -nullrhi -nosplash -nosound -stdout -FullStdOutLogOutput
