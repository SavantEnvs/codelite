#!/usr/bin/env bash
#
# mayhem/test.sh — run upstream's ctest suite (Tests/CodeliteTest, Tests/CxxParserTests, Tests/PluginTest,
# Plugins/gdbparser: the doctest cases upstream CI runs) and the known-answer self-test, both built by
# mayhem/build.sh. Nothing is excluded. CTRF counts = ctest's JUnit counts + the self-test checks.
#
# The self-test (mayhem/out/selftest*):
# Each check parses a fixed input with the upstream parser and compares the decoded structure with
# the expected value (Markdown block/span events, GDB/MI record fields, gdb children/register names,
# git diff split). A check that prints nothing counts as failed, so a neutered binary fails here.
set -uo pipefail
[ -n "${SOURCE_DATE_EPOCH:-}" ] || unset SOURCE_DATE_EPOCH
: "${SRC:=$(cd "$(dirname "$0")/.." && pwd)}"
cd "$SRC"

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

EXPECTED=(clMarkdownParser_blocks clMarkdownParser_table gdbmi_result_record gdbmi_async_record
          mdparser_styles gdbparser_list_children gdbparser_register_names git_diff_map
          cxx_scope_name cxx_variables cxx_functions cxx_typedefs cxx_expression
          stringutils_build_argv stringutils_strip_colours stringutils_decode_uri stringutils_split_shell
          cxx_variable_scanner cxx_tokenizer cxx_preprocessor)
output=""; rc=0
for b in selftest selftest_strings; do
  BIN="$SRC/mayhem/out/$b"
  if [ ! -x "$BIN" ]; then
    echo "missing $BIN — mayhem/build.sh did not build the self-test" >&2
    emit_ctrf "codelite-selftest" 0 "${#EXPECTED[@]}"
    exit 1
  fi
  out="$("$BIN" 2>&1)" || rc=1
  echo "$out"
  output+="$out"$'\n'
done
passed=0; failed=0
for t in "${EXPECTED[@]}"; do
  if grep -qx "PASS $t" <<<"$output"; then passed=$((passed + 1)); else failed=$((failed + 1)); echo "not passed: $t"; fi
done
[ "$rc" -eq 0 ] || [ "$failed" -gt 0 ] || failed=1

# --- upstream ctest suite ------------------------------------------------------------------------------
TBUILD="$SRC/mayhem/out/test-build"
JUNIT="$SRC/mayhem/out/ctest-junit.xml"
if [ ! -f "$TBUILD/CTestTestfile.cmake" ]; then
  echo "missing $TBUILD — mayhem/build.sh did not build the upstream test suite" >&2
  emit_ctrf "cmake-ctest+codelite-selftest" "$passed" "$((failed + 1))"
  exit 1
fi
rm -f "$JUNIT"
ctest --test-dir "$TBUILD" --output-on-failure --output-junit "$JUNIT" -j "$(nproc)"; crc=$?
# ctest writes the <testsuite> attributes one per line: join lines before matching
attr() { tr '\n\t' '  ' < "$JUNIT" | grep -o "<testsuite [^>]*" | grep -o " $1=\"[0-9]*\"" | head -1 | grep -o "[0-9]*"; }
if [ -f "$JUNIT" ]; then
  c_tests=$(attr tests); c_f=$(attr failures); c_e=$(attr errors); c_s=$(attr skipped); c_d=$(attr disabled)
  c_tests=${c_tests:-0}; c_fail=$(( ${c_f:-0} + ${c_e:-0} )); c_skip=$(( ${c_s:-0} + ${c_d:-0} ))
  c_pass=$(( c_tests - c_fail - c_skip ))
else
  c_tests=0; c_pass=0; c_fail=1; c_skip=0
fi
echo "ctest: $c_tests tests, $c_pass passed, $c_fail failed, $c_skip skipped"
# ctest finding no tests, or failing without a recorded failure, is a failure
if [ "$c_tests" -eq 0 ] || { [ "$crc" -ne 0 ] && [ "$c_fail" -eq 0 ]; }; then c_fail=$((c_fail + 1)); fi
emit_ctrf "cmake-ctest+codelite-selftest" "$((passed + c_pass))" "$((failed + c_fail))" "$c_skip"
