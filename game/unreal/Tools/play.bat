@echo off
rem Plays the training range in a window. Extra arguments are passed on, e.g. Tools\play.bat 192.168.1.20 to join a host.
"C:\Users\pragos\Epic Games\UE_5.8\Engine\Binaries\Win64\UnrealEditor.exe" "%~dp0..\Flatline.uproject" %* -game -windowed -ResX=1600 -ResY=900 -log
