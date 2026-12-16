#!/usr/bin/env bash
#
# mayhem/build.sh — build CodeLite's parser fuzz harnesses, the known-answer self-test and upstream's
# ctest suite (a separate normal CMake build, step 4).
#
# CodeLite is a wxWidgets GUI IDE; its full CMake build needs GTK, a display-less wx GUI stack, libssh,
# sqlite, hunspell and every submodule. The fuzzed parsers are self-contained translation units that
# only need wxBase (non-GUI), so each harness compiles the upstream parser sources directly against
# the distro wxBase 3.2 (wx-config --cxxflags/--libs base), exactly as upstream compiles them, with
# the bundled submodules/md4c for clMarkdownParser and the upstream bison/flex grammars for gdbparser.
# Every upstream source and md4c is compiled with $SANITIZER_FLAGS $DEBUG_FLAGS; wxBase itself is an
# uninstrumented system library. Outputs land in mayhem/out/ (gitignored, so `git clean -ffdX`
# removes them). Re-runnable and offline: it reads only the tree and apt packages baked into the image.
set -euo pipefail

[ -n "${SOURCE_DATE_EPOCH:-}" ] || unset SOURCE_DATE_EPOCH
: "${SANITIZER_FLAGS=-fsanitize=address,undefined -fno-sanitize-recover=all -fno-omit-frame-pointer}"
: "${DEBUG_FLAGS:=-g -gdwarf-3}"
: "${CC:=clang}" ; : "${CXX:=clang++}" ; : "${LIB_FUZZING_ENGINE:=-fsanitize=fuzzer}"
: "${MAYHEM_JOBS:=$(nproc)}"
: "${COVERAGE_FLAGS=}"
: "${SRC:=$(cd "$(dirname "$0")/.." && pwd)}"
export SANITIZER_FLAGS DEBUG_FLAGS CC CXX LIB_FUZZING_ENGINE MAYHEM_JOBS COVERAGE_FLAGS

cd "$SRC"
OUT="$SRC/mayhem/out"
GEN="$OUT/gen"
OBJ="$OUT/obj"
TOBJ="$OUT/test-obj"
mkdir -p "$GEN" "$OBJ" "$TOBJ"

WX_CXXFLAGS="$(wx-config --cxxflags base)"
WX_LIBS="$(wx-config --libs base)"
# CodeLite/macros.h (pulled in by StringUtils.h) includes wx GUI headers, so that one target compiles
# against wx core too. Nothing opens a display: no wxApp is created.
WX_CORE_CXXFLAGS="$(wx-config --cxxflags core,base)"
WX_CORE_LIBS="$(wx-config --libs core,base)"
# codelite_exports.h defines these for shared-library builds; we link the sources statically.
DEFS="-DWXDLLIMPEXP_CL= -DWXDLLIMPEXP_SDK="
INCS="-I$SRC/CxxParser -I$SRC/CodeLite -I$SRC/CodeLite/Cxx -I$SRC/Plugin -I$SRC/Plugins/Debugger -I$SRC/Plugins/git -I$SRC/Plugins/gdbparser -I$GEN -I$SRC/submodules/md4c/src"
CXXSTD="-std=c++20"

[ -f submodules/md4c/src/md4c.c ] || { echo "submodules/md4c is missing (check out submodules)" >&2; exit 1; }

# --- generated gdb result grammar (flags as in Plugins/gdbparser/CMakeLists.txt) --------------------
bison -p gdb_result_ --no-lines --defines="$GEN/gdb_result_parser.h" -o "$GEN/gdb_result_parser.cpp" \
    Plugins/gdbparser/gdb_result.y
flex -Pgdb_result_ --noline --yylineno --batch -o "$GEN/gdbresult.cpp" Plugins/gdbparser/gdb_result.l
# CodeLite's C++ scanner (flags as in CodeLite/CMakeLists.txt)
flex --noline --yylineno --batch -o "$GEN/CxxScanner.cpp" CodeLite/Cxx/CxxScanner.l

# --- generated CxxParser grammars (flags as in CxxParser/CMakeLists.txt) ----------------------------
bison -p cl_scope_ --no-lines --defines="$GEN/cpp_lexer.h" -o "$GEN/cpp_scope_grammar.cpp" CxxParser/cpp_scope_grammar.y
bison -p cl_typedef_ --no-lines -o "$GEN/typedef_parser.cpp" CxxParser/typedef_grammar.y
bison -p cl_var_ --no-lines -o "$GEN/var_parser.cpp" CxxParser/cpp_variables_grammar.y
bison -p cl_expr_ --no-lines -o "$GEN/cpp_expr_parser.cpp" CxxParser/expr_grammar.y
bison -p cl_func_ --no-lines -o "$GEN/cpp_func_parser.cpp" CxxParser/cpp_func_parser.y
flex -Pcl_scope_ --noline --yylineno --batch -o "$GEN/cpp.cpp" CxxParser/cpp.l
flex -Pcl_expr_ --noline --yylineno --batch -o "$GEN/expr_lexer.cpp" CxxParser/expr_lexer.l

# Upstream sources under test: name -> source file.
CXX_SRCS=(
    CodeLite/clMarkdownParser.cpp
    Plugins/Debugger/gdbmi.cpp
    Plugin/mdparser.cpp
    Plugins/git/GitDiffOutputParser.cpp
    "$GEN/gdb_result_parser.cpp"
    "$GEN/gdbresult.cpp"
    CxxParser/expression_result.cpp
    CxxParser/function.cpp
    CxxParser/variable.cpp
    "$GEN/cpp_scope_grammar.cpp"
    "$GEN/typedef_parser.cpp"
    "$GEN/var_parser.cpp"
    "$GEN/cpp_expr_parser.cpp"
    "$GEN/cpp_func_parser.cpp"
    "$GEN/cpp.cpp"
    "$GEN/expr_lexer.cpp"
)
# the two CxxParser lexers get a bigger buffer, as CxxParser/CMakeLists.txt sets
declare -A EXTRA=([cpp.cpp]="-DYY_BUF_SIZE=(16384*5)" [expr_lexer.cpp]="-DYY_BUF_SIZE=(16384*5)")
C_SRCS=(submodules/md4c/src/md4c.c submodules/md4c/src/entity.c)

# Sources whose headers (CodeLite/macros.h) pull in wx GUI headers: compiled against wx core too.
# Nothing opens a display: no wxApp is created.
CORE_SRCS=(
    CodeLite/StringUtils.cpp
    CodeLite/file_logger.cpp
    CodeLite/cl_standard_paths.cpp
    CodeLite/Cxx/CxxLexerAPI.cpp
    CodeLite/Cxx/CxxTokenizer.cpp
    CodeLite/Cxx/CxxVariable.cpp
    CodeLite/Cxx/CxxVariableScanner.cpp
    CodeLite/Cxx/CxxPreProcessor.cpp
    CodeLite/Cxx/CxxPreProcessorScanner.cpp
    CodeLite/Cxx/CxxPreProcessorExpression.cpp
    "$GEN/CxxScanner.cpp"
)

objname() { local b; b="$(basename "$1")"; echo "${b%.*}.o"; }

# compile <objdir> <cflags...> -- builds every upstream source into <objdir>
compile_all() {
    local dir="$1"; shift
    local flags="$*"
    local pids=()
    for s in "${C_SRCS[@]}"; do
        $CC $flags -c "$s" -o "$dir/$(objname "$s")" & pids+=($!)
    done
    for s in "${CXX_SRCS[@]}"; do
        $CXX $flags $CXXSTD $WX_CXXFLAGS $DEFS $INCS ${EXTRA[$(basename "$s")]:-} -c "$s" -o "$dir/$(objname "$s")" & pids+=($!)
    done
    for p in "${pids[@]}"; do wait "$p"; done
}

compile_core() {
    local dir="$1"; shift
    local flags="$*"
    local pids=()
    for s in "${CORE_SRCS[@]}"; do
        $CXX $flags $CXXSTD $WX_CORE_CXXFLAGS $DEFS $INCS -c "$s" -o "$dir/$(objname "$s")" & pids+=($!)
    done
    for p in "${pids[@]}"; do wait "$p"; done
}

# --- 1) sanitized + instrumented project objects ----------------------------------------------------
compile_all "$OBJ" $SANITIZER_FLAGS $DEBUG_FLAGS -O1 -fsanitize=fuzzer-no-link
$CXX $SANITIZER_FLAGS $DEBUG_FLAGS -c mayhem/lsan_off.cc -o "$OBJ/lsan_off.o"
$CC $SANITIZER_FLAGS $DEBUG_FLAGS -c "$STANDALONE_FUZZ_MAIN" -o "$OBJ/standalone_main.o"
compile_core "$OBJ" $SANITIZER_FLAGS $DEBUG_FLAGS -O1 -fsanitize=fuzzer-no-link

# --- 2) harnesses: fuzzer + standalone reproducer ---------------------------------------------------
# target -> objects it links (beyond its harness)
declare -A DEPS=(
    [markdown_parser_fuzz]="clMarkdownParser.o md4c.o entity.o"
    [mdparser_fuzz]="mdparser.o"
    [gdb_result_fuzz]="gdb_result_parser.o gdbresult.o"
    [git_diff_fuzz]="GitDiffOutputParser.o"
    [string_utils_fuzz]="StringUtils.o"
    [cxx_preprocessor_fuzz]="CxxPreProcessor.o CxxPreProcessorScanner.o CxxPreProcessorExpression.o CxxScanner.o CxxLexerAPI.o file_logger.o cl_standard_paths.o"
    [cxx_scanner_fuzz]="CxxScanner.o CxxLexerAPI.o CxxTokenizer.o CxxVariable.o CxxVariableScanner.o file_logger.o cl_standard_paths.o"
    [cxx_parser_fuzz]="expression_result.o function.o variable.o cpp_scope_grammar.o typedef_parser.o var_parser.o cpp_expr_parser.o cpp_func_parser.o cpp.o expr_lexer.o"
)
for t in "${!DEPS[@]}"; do
    cxxflags="$WX_CXXFLAGS"; libs="$WX_LIBS"
    case "$t" in string_utils_fuzz|cxx_scanner_fuzz|cxx_preprocessor_fuzz) cxxflags="$WX_CORE_CXXFLAGS"; libs="$WX_CORE_LIBS";; esac
    objs=()
    for o in ${DEPS[$t]}; do objs+=("$OBJ/$o"); done
    $CXX $SANITIZER_FLAGS $DEBUG_FLAGS -O1 -fsanitize=fuzzer-no-link $CXXSTD $cxxflags $DEFS $INCS \
        -c "mayhem/harnesses/$t.cpp" -o "$OBJ/$t.harness.o"
    $CXX $SANITIZER_FLAGS $DEBUG_FLAGS $LIB_FUZZING_ENGINE "$OBJ/$t.harness.o" "${objs[@]}" "$OBJ/lsan_off.o" \
        $libs -o "$OUT/$t"
    $CXX $SANITIZER_FLAGS $DEBUG_FLAGS "$OBJ/standalone_main.o" "$OBJ/$t.harness.o" "${objs[@]}" "$OBJ/lsan_off.o" \
        $libs -o "$OUT/$t-standalone"
done

# --- 3) known-answer self-test, normal flags (no sanitizers) -----------------------------------------
compile_all "$TOBJ" -O1 $COVERAGE_FLAGS
$CXX -O1 $COVERAGE_FLAGS $CXXSTD $WX_CXXFLAGS $DEFS $INCS -c mayhem/selftest/selftest.cpp -o "$TOBJ/selftest.o"
$CXX $COVERAGE_FLAGS "$TOBJ"/*.o $WX_LIBS -o "$OUT/selftest"
mkdir -p "$TOBJ/strings"
compile_core "$TOBJ/strings" -O1 $COVERAGE_FLAGS
$CXX -O1 $COVERAGE_FLAGS $CXXSTD $WX_CORE_CXXFLAGS $DEFS $INCS -c mayhem/selftest/selftest_strings.cpp \
    -o "$TOBJ/strings/selftest_strings.o"
$CXX $COVERAGE_FLAGS "$TOBJ"/strings/*.o $WX_CORE_LIBS -o "$OUT/selftest_strings"

# --- 4) upstream test suite, normal flags (no sanitizers) -------------------------------------------
# The same configure upstream CI runs (.github/workflows/ubuntu.yml: -DBUILD_TESTING=1, here without
# SFTP), building only the ctest executables and what they link: Tests/CodeliteTest,
# Tests/CxxParserTests (CxxLocalVariables), Tests/PluginTest and Plugins/gdbparser. test.sh runs ctest.
# CMake reads $CC/$CXX; its generated files in the source tree (.wxcrafter-environment, *_bitmaps.xrc)
# are gitignored upstream.
TBUILD="$OUT/test-build"
cmake -S "$SRC" -B "$TBUILD" -DCMAKE_BUILD_TYPE=Release -DBUILD_TESTING=1 -DENABLE_SFTP=0 \
    -DCMAKE_C_FLAGS="$COVERAGE_FLAGS" -DCMAKE_CXX_FLAGS="$COVERAGE_FLAGS"
cmake --build "$TBUILD" -j "$MAYHEM_JOBS" --target CodeliteTest CxxLocalVariables PluginTest gdbparser

ls -l "$OUT"
