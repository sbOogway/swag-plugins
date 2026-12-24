#!/bin/bash
# Makes FL Studio presets (.fst) from the examples, and puts them where FL Studio's wrapper and browser find them:
# Documents/Image-Line/FL Studio/Presets/Plugin presets/{Effects/SwagFaust, Generators/SwagFaust Synth}
# Each one is the state of the plug-in after it has compiled the example, with the controls at their defaults.
# Run it in Git Bash, after building the VST3s (tests/run.sh builds them and the test host that writes the presets)
# make-fl-presets.sh [output folder]: by default FL Studio's
set -e
cd "$(dirname "$0")/.."
OUT="${1:-$(cygpath -u "$USERPROFILE")/Documents/Image-Line/FL Studio/Presets/Plugin presets}"
[ -f build-win/tests/host_test.exe ] || cmd //c "tests\\build_host.bat"

make() # <bundle> <examples> <folder> [synth]
{
  rm -f "$OUT/$3/"*.fst 2>/dev/null || true
  ./build-win/tests/host_test.exe "$(cygpath -w "$PWD/build-win/$1.vst3/Contents/x86_64-win/$1.vst3")" presets "$(cygpath -w "$PWD/resources/$2")" "$(cygpath -w "$OUT/$3")" $4 | grep -v "^ok"
}

make SwagFaust examples "Effects/SwagFaust"
make SwagFaustSynth synth-examples "Generators/SwagFaust Synth" synth
