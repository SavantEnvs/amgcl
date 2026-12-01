#!/usr/bin/env bash
# mayhem/build.sh — build the amgcl fuzz harnesses (+ standalone reproducers) and the upstream
# Boost.Test suite. amgcl is header-only, so "the project" is compiled into each harness TU with
# $SANITIZER_FLAGS $DEBUG_FLAGS; the tests are built separately with the project's normal flags.
set -euo pipefail
[ -n "${SOURCE_DATE_EPOCH:-}" ] || unset SOURCE_DATE_EPOCH
: "${SANITIZER_FLAGS=-fsanitize=address,undefined -fno-sanitize-recover=all -fno-omit-frame-pointer}"
: "${DEBUG_FLAGS:=-g -gdwarf-3}"
: "${CC:=clang}" ; : "${CXX:=clang++}" ; : "${LIB_FUZZING_ENGINE:=-fsanitize=fuzzer}"
: "${STANDALONE_FUZZ_MAIN:=/opt/mayhem/StandaloneFuzzTargetMain.c}"
: "${MAYHEM_JOBS:=$(nproc)}"
: "${COVERAGE_FLAGS=}"
export SANITIZER_FLAGS DEBUG_FLAGS CC CXX LIB_FUZZING_ENGINE STANDALONE_FUZZ_MAIN MAYHEM_JOBS COVERAGE_FLAGS

cd "$SRC"
HARNESSES="fuzz_mm_solver fuzz_binary_io fuzz_json_runtime fuzz_mm_io fuzz_block_solver fuzz_complex_solver fuzz_schur_cpr"
OBJ="$SRC/build-fuzz"            # gitignored by upstream's `build*`
mkdir -p "$OBJ"

# 1) Fuzz harnesses: compile each TU once (sanitized + coverage-instrumented), link it twice.
# shellcheck disable=SC2086
$CXX $SANITIZER_FLAGS $DEBUG_FLAGS -c "$SRC/mayhem/lsan_off.cc" -o "$OBJ/lsan_off.o"
# shellcheck disable=SC2086
$CC $SANITIZER_FLAGS $DEBUG_FLAGS -c "$STANDALONE_FUZZ_MAIN" -o "$OBJ/standalone_main.o"
# UBSan relaxation: amgcl uses `&vec[0]` on possibly-empty std::vectors throughout (io/mm.hpp
# sort_row loop, io/binary.hpp read(), reorder/cuthill_mckee.hpp, ...). Binding a reference to the
# null data() of an empty vector trips UBSan's `null` check on almost every empty (sub)matrix within
# seconds, without any memory access; the same `&col[0] + beg` then trips `pointer-overflow`
# ("applying zero offset to null pointer", io/mm.hpp:233). Only these two checks are relaxed; ASan and the rest of UBSan
# stay on and halting (a real null dereference still crashes as SEGV under ASan).
UBSAN_RELAX="-fno-sanitize=null,pointer-overflow"
export OBJ UBSAN_RELAX
printf '%s\n' $HARNESSES | xargs -P "$MAYHEM_JOBS" -I{} bash -c '
  set -euo pipefail
  $CXX -std=c++17 -O1 $SANITIZER_FLAGS $UBSAN_RELAX $DEBUG_FLAGS -fsanitize=fuzzer-no-link \
      -I"$SRC" -c "$SRC/mayhem/harnesses/{}.cpp" -o "$OBJ/{}.o"
  $CXX $SANITIZER_FLAGS $DEBUG_FLAGS $LIB_FUZZING_ENGINE "$OBJ/{}.o" "$OBJ/lsan_off.o" -o "$SRC/{}"
  $CXX $SANITIZER_FLAGS $DEBUG_FLAGS "$OBJ/{}.o" "$OBJ/standalone_main.o" "$OBJ/lsan_off.o" -o "$SRC/{}-standalone"
'

# 2) Upstream Boost.Test suite, normal flags (independent of the sanitized build above).
TESTS="test_io test_skyline_lu test_qr test_static_matrix test_complex_erf"
env -u CFLAGS -u CXXFLAGS -u LDFLAGS cmake -S "$SRC" -B "$SRC/build-tests" -DCMAKE_BUILD_TYPE=Release \
    -DAMGCL_BUILD_TESTS=ON -DAMGCL_BUILD_EXAMPLES=OFF \
    -DCMAKE_CXX_FLAGS="$COVERAGE_FLAGS" -DCMAKE_EXE_LINKER_FLAGS="$COVERAGE_FLAGS"
# shellcheck disable=SC2086
env -u CFLAGS -u CXXFLAGS -u LDFLAGS cmake --build "$SRC/build-tests" -j"$MAYHEM_JOBS" --target $TESTS
