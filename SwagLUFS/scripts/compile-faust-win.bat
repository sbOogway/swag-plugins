@echo off
REM - Compiles SwagLUFS.dsp to the C++ class LUFSDSP, in LUFSDSP.hpp
REM - CALL compile-faust-win.bat faust.exe faust_arch.cpp SwagLUFS.dsp outputFolder
setlocal
if not exist "%~4" mkdir "%~4"
"%~1" -i -double -cn LUFSDSP -a "%~2" -o "%~4\LUFSDSP.hpp" "%~3"
exit /b %ERRORLEVEL%
