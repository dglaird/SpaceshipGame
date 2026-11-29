@echo off
setlocal
if "%~2"=="" (
    echo Usage: PackageWindows.bat VERSION "PATH_TO_UNREAL_ENGINE"
    exit /b 2
)
set "VERSION=%~1"
set "UE_ROOT=%~2"
for %%I in ("%~dp0..") do set "PROJECT=%%~fI"
set "OUTPUT=%PROJECT%\..\Builds\SpaceshipGame-v%VERSION%-Windows"
if exist "%OUTPUT%" (
    echo Build already exists: "%OUTPUT%"
    exit /b 1
)
call "%UE_ROOT%\Engine\Build\BatchFiles\RunUAT.bat" BuildCookRun -project="%PROJECT%\SpaceshipGame.uproject" -noP4 -platform=Win64 -clientconfig=Development -build -cook -stage -pak -archive -archivedirectory="%OUTPUT%" -utf8output "-ini:Game:[/Script/EngineSettings.GeneralProjectSettings]:ProjectVersion=%VERSION%"
exit /b %ERRORLEVEL%
