@echo off
REM Copies the Faust compiler and its libraries into the VST3 bundle, so that it doesn't need an installed Faust
REM copy-faust-win.bat <.ext> <name> <platform> <build dir> <VST3 folder> <Faust install>
if not "%~1"==".vst3" exit /b 0
if not "%~3"=="x64" exit /b 0
call :copy "%~4\%~2.vst3\Contents" "%~6"
if exist "%~5\%~2.vst3" call :copy "%~5\%~2.vst3\Contents" "%~6"
exit /b 0

:copy
echo Copying Faust to %~1
if not exist "%~1\Resources\faust" mkdir "%~1\Resources\faust"
xcopy /D /Y /Q "%~2\lib\faust.dll" "%~1\x86_64-win\"
xcopy /D /Y /Q "%~2\share\faust\*.lib" "%~1\Resources\faust\"
exit /b 0
