@echo off
REM Compiles SwagLUFS.dsp with faust and builds the meter test
call "C:\Program Files\Microsoft Visual Studio\2022\Community\VC\Auxiliary\Build\vcvars64.bat" >nul
cd /d "%~dp0"
if "%FAUST_PATH%"=="" set "FAUST_PATH=C:\Program Files\Faust"
call ..\scripts\compile-faust-win.bat "%FAUST_PATH%\bin\faust.exe" ..\faust_arch.cpp ..\SwagLUFS.dsp ..\build-win\faust || exit /b 1
if not exist ..\build-win\tests mkdir ..\build-win\tests
cl /nologo /std:c++17 /O2 /EHsc /MT /W3 /D_USE_MATH_DEFINES /I.. /I..\build-win\faust /I"%FAUST_PATH%\include" meter_test.cpp /Fo..\build-win\tests\ /Fe..\build-win\tests\meter_test.exe
