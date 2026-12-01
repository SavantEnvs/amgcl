#!/usr/bin/env bash
#
# mayhem/test.sh — RUN this repo's OWN functional test suite (already built by mayhem/build.sh).
# exit 0 = pass. EDIT per repo. PATCH-grade oracle: after an agent patches the source, the grader
# rebuilds (build.sh) then runs this. DELETE this file if the repo has no meaningful tests.
#
# IMPORTANT:
#  * Must assert BEHAVIOR/OUTPUT, not just exit status. The oracle has to check asserted values /
#    golden-output diffs / known-answer results — so a PATCH that "fixes" a bug by making the program
#    exit(0) (or any no-op) FAILS here. Running inputs and checking only "exit 0 / didn't crash" is
#    NOT a functional test (it's trivially reward-hackable) — use the project's real assertion suite.
#  * Do NOT build here — mayhem/build.sh already compiled the test suite (with the project's normal
#    flags). This script only RUNS the pre-built tests and reports counts. If the test runner is
#    missing, that's a build.sh bug — fail loudly rather than silently rebuilding.
#  * REQUIRED OUTPUT — a CTRF (https://ctrf.io) summary so Mayhem/the PATCH grader reads the counts:
#      - writes a CTRF JSON report to ${CTRF_REPORT:-$SRC/ctrf-report.json}, and
#      - prints a one-line `CTRF {...}` marker to stdout (same JSON, compact).
#    Only `results.summary` (with tests/passed/failed/pending/skipped/other) is required.
#    Use the emit_ctrf helper below; it computes tests = passed+failed+skipped and sets the exit
#    code (0 iff failed==0). Map your framework's output to passed/failed/skipped.
set -uo pipefail
[ -n "${SOURCE_DATE_EPOCH:-}" ] || unset SOURCE_DATE_EPOCH
: "${MAYHEM_JOBS:=$(nproc)}"   # build parallelism; env-overridable, falls back to nproc (use -j"$MAYHEM_JOBS")
cd "$SRC"

# emit_ctrf <tool> <passed> <failed> [skipped] [pending] [other]
# Writes a CTRF report (file + stdout `CTRF {...}` marker) and returns non-zero iff failed>0.
emit_ctrf() {
  local tool="$1" passed="$2" failed="$3" skipped="${4:-0}" pending="${5:-0}" other="${6:-0}"
  local tests=$(( passed + failed + skipped + pending + other ))
  cat > "${CTRF_REPORT:-$SRC/ctrf-report.json}" <<JSON
{
  "results": {
    "tool": { "name": "$tool" },
    "summary": {
      "tests": $tests,
      "passed": $passed,
      "failed": $failed,
      "pending": $pending,
      "skipped": $skipped,
      "other": $other
    }
  }
}
JSON
  printf 'CTRF {"results":{"tool":{"name":"%s"},"summary":{"tests":%d,"passed":%d,"failed":%d,"pending":%d,"skipped":%d,"other":%d}}}\n' \
    "$tool" "$tests" "$passed" "$failed" "$pending" "$skipped" "$other"
  [ "$failed" -eq 0 ]
}

# Run upstream's Boost.Test binaries (built by mayhem/build.sh into build-tests/tests/). Each must
# print its Boost.Test report "Test module ... has passed with:" / "N test case(s) out of N passed";
# a binary that is missing, prints no report (e.g. neutered to exit(0)) or reports failures fails.
TESTS="test_io test_skyline_lu test_qr test_static_matrix test_complex_erf"
passed=0; failed=0
for t in $TESTS; do
  bin="$SRC/build-tests/tests/$t"
  if [ ! -x "$bin" ]; then echo "MISSING $bin (build.sh should have built it)"; failed=$((failed+1)); continue; fi
  out=$("$bin" --report_level=short 2>&1); rc=$?
  echo "$out" | tail -n 3
  line=$(echo "$out" | grep -A1 -E 'has passed with:' | grep -E 'test cases? out of' | head -1)
  p=$(echo "$line" | sed -nE 's/^ *([0-9]+) test cases? out of ([0-9]+) passed.*/\1/p')
  tot=$(echo "$line" | sed -nE 's/^ *([0-9]+) test cases? out of ([0-9]+) passed.*/\2/p')
  if [ $rc -eq 0 ] && [ -n "$p" ] && [ "$p" = "$tot" ] && [ "$p" -gt 0 ]; then
    passed=$((passed+p)); echo "PASS $t ($p cases)"
  else
    failed=$((failed+1)); echo "FAIL $t (rc=$rc)"
  fi
done
emit_ctrf "boost-test" "$passed" "$failed" 0
