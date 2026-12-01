#!/usr/bin/env bash
#
# mayhem/test.sh — run opendps's functional tests (built by mayhem/build.sh) and report CTRF.
#   * opendps/tests/past_test.c (upstream): write/erase/read/compaction of the past store; it prints
#     "All tests passed" only when every one of its checks passes (its exit code is always 0).
#   * mayhem/tests/uframe_kat.c: known-answer tests of the uframe/protocol wire format.
set -uo pipefail
[ -n "${SOURCE_DATE_EPOCH:-}" ] || unset SOURCE_DATE_EPOCH
cd "$SRC"
T="$SRC/mayhem/out/tests"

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

for b in past_test uframe_kat; do
  [ -x "$T/$b" ] || { echo "missing $T/$b — mayhem/build.sh did not build it" >&2; exit 1; }
done

passed=0; failed=0

out=$("$T/past_test" 2>&1); rc=$?
echo "$out"
if [ $rc -eq 0 ] && grep -qx 'All tests passed' <<<"$out"; then passed=$((passed+1)); else failed=$((failed+1)); fi

out=$("$T/uframe_kat" 2>&1); rc=$?
echo "$out"
p=$(grep -c '^PASS ' <<<"$out"); f=$(grep -c '^FAIL ' <<<"$out")
passed=$((passed+p)); failed=$((failed+f))
# the KAT suite has 11 checks: a crash or a short run counts the missing ones as failed
missing=$(( 11 - p - f ))
if [ $missing -gt 0 ]; then failed=$((failed+missing)); elif [ $rc -ne 0 ] && [ $f -eq 0 ]; then failed=$((failed+1)); fi

emit_ctrf "opendps-tests" "$passed" "$failed"
