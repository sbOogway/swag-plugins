#!/bin/bash
# Builds and runs the meter test. Run in Git Bash
cd "$(dirname "$0")/.."
cmd //c "tests\\build.bat" 2>&1 | grep -iE "error|warning"
./build-win/tests/meter_test.exe
