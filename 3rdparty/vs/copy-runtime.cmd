@echo off
rem Post-build step of the x64 (Piper) build: puts next to UltraTTS.exe what it
rem needs at run time besides Qt - onnxruntime, espeak-ng's pronunciation data,
rem and the licenses of everything compiled in.
rem
rem Usage: copy-runtime.cmd <output directory>
setlocal

set TP=%~dp0..
set OUT=%~1
if "%OUT%"=="" (
	echo copy-runtime: no output directory given
	exit /b 1
)

xcopy /d /y /q "%TP%\onnxruntime\lib\win-x64\onnxruntime.dll" "%OUT%\" >nul || exit /b 1
xcopy /d /e /i /y /q "%TP%\espeak-ng-data" "%OUT%\espeak-ng-data" >nul || exit /b 1
rem Tesseract's language data for the screen OCR: English and German to start
rem with. /d: a language downloaded since is never overwritten by an older one.
xcopy /d /i /y /q "%TP%\tessdata\*.traineddata" "%OUT%\tessdata" >nul || exit /b 1

if not exist "%OUT%\voices" mkdir "%OUT%\voices"
if not exist "%OUT%\licenses" mkdir "%OUT%\licenses"

set LIC=%OUT%\licenses
if exist "%TP%\..\LICENSE" copy /y "%TP%\..\LICENSE" "%LIC%\UltraTTS.txt" >nul
copy /y "%TP%\piper\COPYING" "%LIC%\piper.txt" >nul
copy /y "%TP%\piper\licenses\LICENSE.g2pW-Apache-2.0" "%LIC%\LICENSE.g2pW-Apache-2.0.txt" >nul
copy /y "%TP%\espeak-ng\COPYING" "%LIC%\espeak-ng.txt" >nul
copy /y "%TP%\open_jtalk\src\COPYING" "%LIC%\open_jtalk.txt" >nul
copy /y "%TP%\sonic\LICENSE" "%LIC%\sonic.txt" >nul
copy /y "%TP%\miniaudio\LICENSE" "%LIC%\miniaudio.txt" >nul
copy /y "%TP%\..\cld\LICENSE" "%LIC%\cld.txt" >nul
copy /y "%TP%\onnxruntime\LICENSE" "%LIC%\onnxruntime.txt" >nul
copy /y "%TP%\tesseract\LICENSE" "%LIC%\tesseract.txt" >nul
copy /y "%TP%\leptonica\leptonica-license.txt" "%LIC%\leptonica.txt" >nul
copy /y "%TP%\tessdata\LICENSE" "%LIC%\tessdata.txt" >nul
copy /y "%TP%\onnxruntime\ThirdPartyNotices.txt" "%LIC%\onnxruntime-ThirdPartyNotices.txt" >nul

endlocal
exit /b 0
