@echo off
rem Package Afterglow for Windows x64 (Shipping) with UAT BuildCookRun.
rem Set UE_ROOT to the engine directory if installed elsewhere.
setlocal
if "%UE_ROOT%"=="" set "UE_ROOT=E:\Epic Games\UE_5.8"
set "PROJ=%~dp0Afterglow.uproject"
if not defined AFTERGLOW_BUILD_DIR set "AFTERGLOW_BUILD_DIR=%~dp0..\..\AfterglowBuild"
set "OUT=%AFTERGLOW_BUILD_DIR%"
if not exist "%OUT%" mkdir "%OUT%"
call "%UE_ROOT%\Engine\Build\BatchFiles\RunUAT.bat" BuildCookRun ^
  -project="%PROJ%" -noP4 -platform=Win64 -clientconfig=Shipping ^
  -build -cook -stage -pak -archive -archivedirectory="%OUT%" ^
  -applocaldirectory="%UE_ROOT%\Engine\Binaries\ThirdParty\AppLocalDependencies" ^
  -map=AfterglowNightWatchExterior+AfterglowLevel2+AfterglowLevel3 -utf8output -nocompileeditor -unattended -nodebuginfo
if errorlevel 1 exit /b 1
echo Packaged to %OUT%\Windows
