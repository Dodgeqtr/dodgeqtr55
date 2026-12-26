@setlocal
@pushd %~dp0

@set _RESULT=0
@set _C=Debug
@set _L=%~dp0..\..\..\build\logs
:parse_args
@if /i "%1"=="release" set _C=Release
@if /i "%1"=="test" set RuntimeTestsEnabled=true
@if not "%1"=="" shift & goto parse_args

@set _B=%~dp0..\..\..\build\IntegrationBurn\%_C%

@echo Burn integration tests %_C%

msbuild -Restore -p:Configuration=%_C% -tl -nologo -m -warnaserror -bl:%_L%\test_burn_build.binlog || exit /b
msbuild -Restore TestData\TestData.proj -p:Configuration=%_C% -tl -nologo -m -warnaserror -bl:%_L%\test_burn_data_build.binlog || exit /b

"%_B%\net462\win-x86\testexe.exe" /dm "%_B%\net10.0-windows\testhost.exe" || exit /b
mt.exe -manifest "WixToolsetTest.BurnE2E\testhost.longpathaware.manifest" -updateresource:"%_B%\net10.0-windows\testhost.exe" || exit /b

@if not "%RuntimeTestsEnabled%"=="true" goto :LExit

@rem Only the disposable hosted runner can opt in to the same-volume Burn runtime control.
@if not defined WIX_CI_BURN_RUNTIME_TEMP goto :RunBurnRuntimeTests
@if not "%RUNNER_ENVIRONMENT%"=="github-hosted" exit /b 1
@if not "%RUNNER_OS%"=="Windows" exit /b 1
@if not exist "%WIX_CI_BURN_RUNTIME_TEMP%" exit /b 1
@set "TEMP=%WIX_CI_BURN_RUNTIME_TEMP%"
@set "TMP=%WIX_CI_BURN_RUNTIME_TEMP%"
powershell.exe -NoProfile -Command "$ErrorActionPreference='Stop'; $a=[IO.Path]::GetFullPath([IO.Path]::GetTempPath()).TrimEnd([char]92); $d=[IO.DriveInfo]::new([IO.Path]::GetPathRoot($a)); $m=[IO.Path]::GetPathRoot([Environment]::GetFolderPath('CommonApplicationData')); $u=[IO.Path]::GetPathRoot([Environment]::GetFolderPath('LocalApplicationData')); if ($a -ne $env:WIX_CI_BURN_RUNTIME_TEMP -or $d.Name -ne $m -or $d.Name -ne $u -or $d.DriveFormat -ne 'NTFS' -or $d.AvailableFreeSpace -lt 5GB) { throw 'Burn runtime temp not on measured default package-cache volume' }; $probe=Join-Path $a 'wix-burn-runtime-write-check.txt'; try { [IO.File]::WriteAllText($probe,'wix-temp-probe'); if ([IO.File]::ReadAllText($probe) -ne 'wix-temp-probe') { throw 'Burn runtime temp write check failed' } } finally { if ([IO.File]::Exists($probe)) { [IO.File]::Delete($probe) } }; if ([IO.File]::Exists($probe)) { throw 'Burn runtime temp probe cleanup failed' }; Write-Host ('Actual Burn runtime temp: ' + $a)" || exit /b 1
:RunBurnRuntimeTests

dotnet test -c %_C% WixToolsetTest.BurnE2E --nologo --no-build -l "trx;LogFileName=%_L%\TestResults\WixToolsetTest.BurnE2E.trx" || exit /b

:LExit
@popd
@endlocal
