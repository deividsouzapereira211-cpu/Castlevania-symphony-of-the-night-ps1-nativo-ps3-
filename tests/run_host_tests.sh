#!/bin/bash
# Roda no PC (Codespaces serve): recompila os EXEs de teste e confere o runtime. Uso: bash tests/run_host_tests.sh
set -e
cd "$(dirname "$0")/.."
mkdir -p build_test/source
SRC="ps1rt/source/ps1cpu.cpp ps1rt/source/ps1mem.cpp ps1rt/source/gp0.cpp ps1rt/source/ps1log.cpp"
run() {  # nome exe asm teste.cpp
  rm -f build_test/source/*
  python3 tests/make_selftest_exe.py build_test/$1.EXE $2 >/dev/null
  python3 tools/psxrecomp.py build_test --exe build_test/$1.EXE >/dev/null
  g++ -O1 -Wall -Wno-unused-label -Ips1rt/include -o build_test/$1 $3 $SRC build_test/source/exe_gen_*.cpp
  ./build_test/$1 build_test/$1.EXE | tail -1
}
run SELFTEST tools/selftest.asm tests/host_test.cpp
run HLE tests/hle_test.asm tests/host_test_hle.cpp
python3 tests/test_disc_tools.py | tail -1
