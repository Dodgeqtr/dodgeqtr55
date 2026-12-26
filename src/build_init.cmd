@echo off
setlocal
pushd %~dp0

if not exist ..\build\artifacts md ..\build\artifacts
if not exist ..\build\logs\crashdumps md ..\build\logs\crashdumps
if not exist ..\build\logs\TestResults md ..\build\logs\TestResults

msbuild -Restore internal\SetBuildNumber\SomeVerInit.verproj -nologo

set "BUILD_RESULT=%ERRORLEVEL%"

popd
endlocal & exit /b %BUILD_RESULT%
