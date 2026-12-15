@echo off
rem Package Afterglow for Windows x64 (Shipping) with UAT BuildCookRun.
rem Usage: set UE_ROOT if the engine is not installed at E:/Epic Games\UE_5.8
setlocal
if "%UE_ROOT%"=="" set UE_ROOT=E:/Epic Games\UE_5.8
set "PROJ=%~dp0Afterglow.uproject"
set "OUT=%~dp0..\..\AfterglowBuild"
if not exist "%OUT%" mkdir "%OUT%"
call "%UE_ROOT%\Engine\Build\BatchFiles\RunUAT.bat" BuildCookRun ^
  -project="%PROJ%" -noP4 -platform=Win64 -clientconfig=Shipping ^
  -cook -stage -pak -archive -archivedirectory="%OUT%" ^
  -map=AfterglowNightWatchExterior -utf8output -nocompileeditor -unattended -nocompile -nodebuginfo
if errorlevel 1 exit /b 1
echo Packaged to %OUT%\Windows
