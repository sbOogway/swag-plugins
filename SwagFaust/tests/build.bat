@echo off
REM Builds the tests that don't need a plug-in or a host, with the same static runtime as the plug-in
call "C:\Program Files\Microsoft Visual Studio\2022\Community\VC\Auxiliary\Build\vcvars64.bat" >nul
cd /d "%~dp0"
if not exist ..\build-win\tests mkdir ..\build-win\tests
cl /nologo /std:c++20 /O2 /EHsc /MT /W3 /wd4505 /I"C:\Program Files\Faust\include" jit_test.cpp ..\FaustCompiler.cpp /Fo..\build-win\tests\ /Fe..\build-win\tests\jit_test.exe
if errorlevel 1 exit /b 1
cl /nologo /std:c11 /O2 /MT /c /utf-8 /wd4267 /I..\third_party\tree-sitter\lib\include /I..\third_party\tree-sitter\lib\src ..\third_party\tree-sitter\lib\src\lib.c /Fo..\build-win\tests\ts_lib.obj
if errorlevel 1 exit /b 1
cl /nologo /std:c11 /O1 /MT /c /utf-8 /I..\third_party\tree-sitter-faust\src ..\third_party\tree-sitter-faust\src\parser.c /Fo..\build-win\tests\ts_faust.obj
if errorlevel 1 exit /b 1
cl /nologo /std:c++20 /O2 /EHsc /MT /W3 /wd4996 /I..\third_party\tree-sitter\lib\include editor_test.cpp ..\SyntaxTree.cpp ..\LibraryIndex.cpp ..\build-win\tests\ts_lib.obj ..\build-win\tests\ts_faust.obj /Fo..\build-win\tests\ /Fe..\build-win\tests\editor_test.exe
