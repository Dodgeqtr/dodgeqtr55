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

@rem Preserve all normal tests above; additionally reproduce the two observed
@rem cache-eviction failures with TEMP/TMP on a physically different volume.
@if not defined WIX_CI_BURN_RUNTIME_TEMP goto :LExit
@if not "%RUNNER_ENVIRONMENT%"=="github-hosted" exit /b 1
@if not "%RUNNER_OS%"=="Windows" exit /b 1
@if not defined WIX_CI_TEST_TEMP exit /b 1
@if not exist "%WIX_CI_TEST_TEMP%" exit /b 1
@set "TEMP=%WIX_CI_TEST_TEMP%"
@set "TMP=%WIX_CI_TEST_TEMP%"
powershell.exe -NoProfile -Command "$ErrorActionPreference='Stop'; $a=[IO.Path]::GetFullPath([IO.Path]::GetTempPath()).TrimEnd([char]92); $d=[IO.DriveInfo]::new([IO.Path]::GetPathRoot($a)); $m=[IO.Path]::GetPathRoot([Environment]::GetFolderPath('CommonApplicationData')); $u=[IO.Path]::GetPathRoot([Environment]::GetFolderPath('LocalApplicationData')); if ($a -ne $env:WIX_CI_TEST_TEMP -or $d.Name -eq $m -or $d.Name -eq $u -or $d.DriveFormat -ne 'NTFS' -or $d.AvailableFreeSpace -lt 5GB) { throw 'Cross-volume Burn regression requires different measured NTFS temp and cache drives' }; $dir=Get-Item -LiteralPath $a -Force; while ($dir) { if ($dir.Attributes -band [IO.FileAttributes]::ReparsePoint) { throw 'Cross-volume temp ancestry must not contain reparse points' }; $dir=$dir.Parent }; $vols=Get-CimInstance Win32_LogicalDisk; $t=($vols | Where-Object { $_.DeviceID -eq $d.Name.TrimEnd([char]92) }).VolumeSerialNumber; $c=($vols | Where-Object { $_.DeviceID -eq $m.TrimEnd([char]92) }).VolumeSerialNumber; $p=($vols | Where-Object { $_.DeviceID -eq $u.TrimEnd([char]92) }).VolumeSerialNumber; if (!$t -or !$c -or !$p -or $t -eq $c -or $t -eq $p) { throw 'Expected distinct actual volume serials' }; Write-Host ('Cross-volume Burn temp: ' + $a + '; cache roots: ' + $m + ', ' + $u)" || exit /b 1
@set "WIX_BURN_REQUIRE_CROSS_VOLUME=1"
dotnet test -c %_C% WixToolsetTest.BurnE2E --nologo --no-build --filter "FullyQualifiedName=WixToolsetTest.BurnE2E.BasicFunctionalityTests.CanInstallAndUninstallSimpleBundle_x86_wixstdba|FullyQualifiedName=WixToolsetTest.BurnE2E.DependencyTests.SkipsCrossScopeDependencyRegistration" -l "trx;LogFileName=%_L%\TestResults\WixToolsetTest.BurnE2E.CrossVolume.trx" || exit /b
powershell.exe -NoProfile -Command "$ErrorActionPreference='Stop'; [xml]$x=Get-Content -LiteralPath '%_L%\TestResults\WixToolsetTest.BurnE2E.CrossVolume.trx' -Raw; $n=[System.Xml.XmlNamespaceManager]::new($x.NameTable); $n.AddNamespace('t',$x.DocumentElement.NamespaceURI); $r=$x.SelectNodes('//t:UnitTestResult',$n); if ($r.Count -ne 2 -or @($r | Where-Object outcome -ne 'Passed').Count -ne 0) { throw 'Both cross-volume Burn regressions must actually pass (no skips)' }; Write-Host 'Both real cross-volume Burn regressions passed'" || exit /b 1

:LExit
@popd
@endlocal
