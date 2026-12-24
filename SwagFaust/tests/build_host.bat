@echo off
REM Builds host_test.exe, with the hosting classes of the VST3 SDK
call "C:\Program Files\Microsoft Visual Studio\2022\Community\VC\Auxiliary\Build\vcvars64.bat" >nul 2>&1
cd /d "%~dp0"
set SDK=..\..\iPlug2\Dependencies\IPlug\VST3_SDK
if not exist ..\build-win\tests\host mkdir ..\build-win\tests\host
cl /nologo /std:c++20 /O2 /EHsc /MT /W3 /wd4996 /DRELEASE=1 /DNOMINMAX /I%SDK% host_test.cpp %SDK%\public.sdk\source\common\memorystream.cpp %SDK%\public.sdk\source\vst\hosting\hostclasses.cpp %SDK%\public.sdk\source\vst\hosting\parameterchanges.cpp %SDK%\public.sdk\source\vst\hosting\eventlist.cpp %SDK%\public.sdk\source\vst\hosting\pluginterfacesupport.cpp %SDK%\public.sdk\source\vst\utility\stringconvert.cpp %SDK%\public.sdk\source\common\commonstringconvert.cpp %SDK%\public.sdk\source\vst\vstinitiids.cpp %SDK%\public.sdk\source\common\commoniids.cpp %SDK%\pluginterfaces\base\*.cpp %SDK%\base\source\baseiids.cpp %SDK%\base\source\fobject.cpp %SDK%\base\source\fdebug.cpp %SDK%\base\source\updatehandler.cpp %SDK%\base\source\fstring.cpp %SDK%\base\source\fbuffer.cpp %SDK%\base\thread\source\flock.cpp /Fo..\build-win\tests\host\ /Fe..\build-win\tests\host_test.exe ole32.lib user32.lib gdi32.lib
