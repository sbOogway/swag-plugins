#!/bin/bash
# Builds and runs all the tests that don't need a host. Run in Git Bash
cd "$(dirname "$0")/.."
MSBUILD="/c/Program Files/Microsoft Visual Studio/2022/Community/MSBuild/Current/Bin/MSBuild.exe"
cmd //c "tests\\build.bat" 2>&1 | grep -iE "error|warning"
./build-win/tests/jit_test.exe "C:\Program Files\Faust\lib\faust.dll" "C:\Program Files\Faust\share\faust" "$(cygpath -w "$PWD/resources/examples")" | grep -vE "^ok"
./build-win/tests/editor_test.exe "C:/Program Files/Faust/share/faust" | grep -E "FAIL|failure"
"$MSBUILD" SwagFaust.sln -t:SwagFaust-app -p:Configuration=Release -p:Platform=x64 -m -v:m -nologo 2>&1 | grep -E "error|warning C.*SwagFaust\\\\[A-Z]"
mkdir -p build-win/shots
powershell -ExecutionPolicy Bypass -File tests/drive_app.ps1 "$(cygpath -w "$PWD/build-win/app/x64/Release/SwagFaust.exe")" "$(cygpath -w "$PWD/build-win/shots")"

# The VST3 is built into build-win only, it isn't installed
"$MSBUILD" SwagFaust.sln "-t:SwagFaust-vst3;SwagFaustSynth-vst3" -p:Configuration=Release -p:Platform=x64 "-p:VST3_X64_PATH=$(cygpath -w "$PWD/build-win/not-installed")" -m -v:m -nologo 2>&1 | grep -E "error"
cmd //c "tests\\build_host.bat" 2>&1 | grep -E "error"
./build-win/tests/host_test.exe "$(cygpath -w "$PWD/build-win/SwagFaust.vst3/Contents/x86_64-win/SwagFaust.vst3")" | grep -vE "^ok|  ok  "
./build-win/tests/host_test.exe "$(cygpath -w "$PWD/build-win/SwagFaustSynth.vst3/Contents/x86_64-win/SwagFaustSynth.vst3")" synth | grep -vE "^ok|  ok  "
