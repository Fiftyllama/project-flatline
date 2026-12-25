@echo off
rem Local network test: a dedicated server and two player windows on this machine.
start "Flatline server" "C:\Users\pragos\Epic Games\UE_5.8\Engine\Binaries\Win64\UnrealEditor-Cmd.exe" "%~dp0..\Flatline.uproject" /Game/Maps/Range -server -log -nullrhi
timeout /t 12 /nobreak >nul
start "" "C:\Users\pragos\Epic Games\UE_5.8\Engine\Binaries\Win64\UnrealEditor.exe" "%~dp0..\Flatline.uproject" 127.0.0.1 -game -windowed -ResX=1100 -ResY=620 -WinX=20 -WinY=60
start "" "C:\Users\pragos\Epic Games\UE_5.8\Engine\Binaries\Win64\UnrealEditor.exe" "%~dp0..\Flatline.uproject" 127.0.0.1 -game -windowed -ResX=1100 -ResY=620 -WinX=1150 -WinY=60
