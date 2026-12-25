@echo off
call "C:\Users\pragos\Epic Games\UE_5.8\Engine\Build\BatchFiles\Build.bat" FlatlineEditor Win64 Development -Project="C:\Users\pragos\projects\project-flatline\game\unreal\Flatline.uproject" -WaitMutex -NoHotReload
exit /b %ERRORLEVEL%
