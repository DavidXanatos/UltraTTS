@echo off
rem Collects the Release build of UltraTTS plus all Qt / VC runtime files into full_release\
setlocal

rem 32-bit Qt the project is built against (do NOT use QTDIR, it may point to a 64-bit Qt)
rem (a QT32DIR set in the environment wins - that is how the GitHub workflow passes its own)
if not defined QT32DIR set QT32DIR=C:\Qt\Qt5.15.16\5.15.16\msvc2022

set SRC=%~dp0Win32\Release
set DST=%~dp0full_release

if not exist "%SRC%\UltraTTS.exe" (
	echo ERROR: "%SRC%\UltraTTS.exe" not found, build the Release^|x86 configuration first.
	exit /b 1
)
if not exist "%QT32DIR%\bin\windeployqt.exe" (
	echo ERROR: windeployqt not found in "%QT32DIR%\bin", fix QT32DIR in this script.
	exit /b 1
)

if exist "%DST%" rmdir /s /q "%DST%"
mkdir "%DST%"

copy /y "%SRC%\UltraTTS.exe" "%DST%\" >nul || exit /b 1
copy /y "%SRC%\UGlobalHotkey.dll" "%DST%\" >nul || exit /b 1

"%QT32DIR%\bin\windeployqt.exe" --release --no-compiler-runtime --no-translations --no-angle --no-opengl-sw --no-system-d3d-compiler --no-quick-import "%DST%\UltraTTS.exe" "%DST%\UGlobalHotkey.dll"
if errorlevel 1 (
	echo ERROR: windeployqt failed.
	exit /b 1
)

rem App-local x86 VC++ runtime, so no vc_redist install is needed on the target machine
set VSDIR=
for /f "usebackq delims=" %%I in (`"%ProgramFiles(x86)%\Microsoft Visual Studio\Installer\vswhere.exe" -latest -property installationPath`) do set VSDIR=%%I
set CRT=
if defined VSDIR for /d %%D in ("%VSDIR%\VC\Redist\MSVC\14.*") do if exist "%%D\x86\Microsoft.VC143.CRT" set CRT=%%D\x86\Microsoft.VC143.CRT
if defined CRT (
	copy /y "%CRT%\*.dll" "%DST%\" >nul
	echo Copied VC runtime from "%CRT%"
) else (
	echo WARNING: x86 VC143 runtime not found, target machine needs vc_redist.x86.exe
)

echo.
echo Done: "%DST%"
endlocal
