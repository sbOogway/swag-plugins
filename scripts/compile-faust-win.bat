@echo off

REM - Compiles each effect in the .dsp file to a C++ class, and writes a FaustCode.hpp that includes them all
REM - CALL compile-faust-win.bat faust.exe IPlugFaust_arch.cpp SwagHumanizer.dsp outputFolder

setlocal
set "FAUST=%~1"
set "ARCH=%~2"
set "DSP=%~3"
set "OUT=%~4"

if not exist "%OUT%" mkdir "%OUT%"
if exist "%OUT%\FaustCode.hpp" del "%OUT%\FaustCode.hpp"

REM - The class, and the name of its process in the .dsp file. CMakeLists.txt has the same list
call :compile DriftDSP driftModule || exit /b 1
call :compile JitterDSP jitterModule || exit /b 1
call :compile TubesDSP tubesModule || exit /b 1
call :compile NoiseDSP noiseModule || exit /b 1
call :compile CrackleDSP crackleModule || exit /b 1
call :compile DropoutsDSP dropoutsModule || exit /b 1

(
  echo #pragma once
  for %%C in (DriftDSP JitterDSP TubesDSP NoiseDSP CrackleDSP DropoutsDSP) do echo #include "%%C.hpp"
) > "%OUT%\FaustCode.hpp"
exit /b 0

:compile
"%FAUST%" -i -double -cn %1 -pn %2 -a "%ARCH%" -o "%OUT%\%1.hpp" "%DSP%"
exit /b %ERRORLEVEL%
