@echo off
rem Collects the Release|x64 build of UltraTTS (Qt 6, Piper) plus all Qt / VC
rem runtime files into full_release_x64\ - the 64-bit counterpart of
rem grab_release.cmd.
setlocal

rem 64-bit Qt the x64 configuration is built against
rem (a QT64DIR set in the environment wins - that is how the GitHub workflow passes its own)
if not defined QT64DIR set QT64DIR=C:\Qt\Qt6.8.4\6.8.4\msvc2022_64

set SRC=%~dp0x64\Release
set DST=%~dp0full_release_x64

if not exist "%SRC%\UltraTTS.exe" (
	echo ERROR: "%SRC%\UltraTTS.exe" not found, build the Release^|x64 configuration first.
	exit /b 1
)
if not exist "%QT64DIR%\bin\windeployqt.exe" (
	echo ERROR: windeployqt not found in "%QT64DIR%\bin", fix QT64DIR in this script.
	exit /b 1
)

if exist "%DST%" rmdir /s /q "%DST%"
mkdir "%DST%"

copy /y "%SRC%\UltraTTS.exe" "%DST%\" >nul || exit /b 1
copy /y "%SRC%\UGlobalHotkey.dll" "%DST%\" >nul || exit /b 1

rem onnxruntime.dll, espeak-ng-data, licenses and an empty voices folder
call "%~dp03rdparty\vs\copy-runtime.cmd" "%DST%"
if errorlevel 1 (
	echo ERROR: copying the Piper runtime files failed.
	exit /b 1
)

"%QT64DIR%\bin\windeployqt.exe" --release --no-compiler-runtime --no-translations --no-opengl-sw --no-system-d3d-compiler --no-quick-import "%DST%\UltraTTS.exe" "%DST%\UGlobalHotkey.dll"
if errorlevel 1 (
	echo ERROR: windeployqt failed.
	exit /b 1
)

rem App-local x64 VC++ runtime, so no vc_redist install is needed on the target machine
set VSDIR=
for /f "usebackq delims=" %%I in (`"%ProgramFiles(x86)%\Microsoft Visual Studio\Installer\vswhere.exe" -latest -property installationPath`) do set VSDIR=%%I
set CRT=
if defined VSDIR for /d %%D in ("%VSDIR%\VC\Redist\MSVC\14.*") do if exist "%%D\x64\Microsoft.VC143.CRT" set CRT=%%D\x64\Microsoft.VC143.CRT
if defined CRT (
	copy /y "%CRT%\*.dll" "%DST%\" >nul
	echo Copied VC runtime from "%CRT%"
) else (
	echo WARNING: x64 VC143 runtime not found, target machine needs vc_redist.x64.exe
)

echo.
echo Done: "%DST%"
endlocal
