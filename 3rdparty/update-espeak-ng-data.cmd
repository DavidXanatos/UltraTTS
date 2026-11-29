@echo off
rem Regenerates 3rdparty\espeak-ng-data from the espeak-ng sources in
rem 3rdparty\espeak-ng. Only needed after updating those sources: the result is
rem kept in the repository, so that the Visual Studio build needs neither CMake
rem nor a run of the freshly built espeak-ng program.
rem
rem The data is the same for every platform (the Linux build compiles its own
rem copy from the same sources, as part of its CMake build).
rem
rem Needs CMake and Visual Studio 2022. Works offline.
setlocal

set TP=%~dp0
set TP=%TP:~0,-1%
set WORK=%TEMP%\utts-espeak-ng-data
set DST=%TP%\espeak-ng-data

if exist "%WORK%" rmdir /s /q "%WORK%"

cmake -S "%TP%\espeak-ng" -B "%WORK%\build" -G "Visual Studio 17 2022" -A x64 ^
	-DCMAKE_INSTALL_PREFIX="%WORK%\install" ^
	-DCMAKE_POLICY_VERSION_MINIMUM=3.5 ^
	-DBUILD_SHARED_LIBS=OFF ^
	-DSONIC_INC="%TP%\sonic" -DSONIC_LIB=unused ^
	-DUSE_ASYNC=OFF -DUSE_MBROLA=OFF -DUSE_LIBSONIC=OFF -DUSE_LIBPCAUDIO=OFF ^
	-DUSE_KLATT=OFF -DUSE_SPEECHPLAYER=OFF ^
	-DEXTRA_cmn=ON -DEXTRA_ru=ON ^
	-DENABLE_TESTS=OFF ^
	"-DCMAKE_C_FLAGS=-DN_PATH_HOME=4096 -utf-8 -W0"
if errorlevel 1 exit /b 1

cmake --build "%WORK%\build" --config Release --target install -- -m -v:m -nologo
if errorlevel 1 exit /b 1

if not exist "%WORK%\install\share\espeak-ng-data\phontab" (
	echo ERROR: the build did not produce espeak-ng-data.
	exit /b 1
)

if exist "%DST%" rmdir /s /q "%DST%"
xcopy /e /i /q /y "%WORK%\install\share\espeak-ng-data" "%DST%" >nul || exit /b 1
rmdir /s /q "%WORK%"

echo.
echo Done: "%DST%"
endlocal
