@echo off
rem Cross-compiles the Linux (SteamOS) game client. Needs the UE Linux cross toolchain (LINUX_MULTIARCH_ROOT).
if "%LINUX_MULTIARCH_ROOT%"=="" set LINUX_MULTIARCH_ROOT=C:\UnrealToolchains\v26_clang-20.1.8-rockylinux8\
call "C:\Users\pragos\Epic Games\UE_5.8\Engine\Build\BatchFiles\Build.bat" Flatline Linux Development -Project="%~dp0..\Flatline.uproject" -WaitMutex -NoHotReload
exit /b %ERRORLEVEL%
