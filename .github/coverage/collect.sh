#!/usr/bin/env bash
# Run from the source root. The base may predate ENABLE_COVERAGE.
set -euo pipefail
shopt -s nullglob
mode=${1:-current}
[[ $mode == current || $mode == base ]] || { echo "Usage: $0 [current|base]" >&2; exit 2; }

suffix=${LLVM_VERSION:+-$LLVM_VERSION}
clang=${CLANG:-clang$suffix}
profdata=${LLVM_PROFDATA:-llvm-profdata$suffix}
cov=${LLVM_COV:-llvm-cov$suffix}

major() {
    "$1" --version | sed -n 's/.*version \([0-9]*\)\..*/\1/p'
}
clang_major=$(major "$clang")
if [[ -z $clang_major || $clang_major != "$(major "$profdata")" ||
      $clang_major != "$(major "$cov")" ]]; then
    echo "Clang, llvm-profdata and llvm-cov must have matching major versions" >&2
    exit 1
fi

flags=(-DENABLE_COVERAGE=ON)
if ! grep -q 'option(ENABLE_COVERAGE' CMakeLists.txt; then
    flags=("-DCMAKE_C_FLAGS=-fprofile-instr-generate -fcoverage-mapping")
fi
cmake -B build-cov -G Ninja -DCMAKE_BUILD_TYPE=Debug -DCMAKE_C_COMPILER="$clang" \
    -DUNIT_TESTING=ON "${flags[@]}"
cmake --build build-cov --parallel 2
profiles=$(mktemp -d "$PWD/build-cov/profiles.XXXXXXXX")
status=0
if [[ -d tests/parser_corpus ]]; then export MCC_CORPUS_DIR="$PWD/tests/parser_corpus"; fi
LLVM_PROFILE_FILE="$profiles/%p-%m.profraw" \
    ctest --test-dir build-cov -j 4 --output-on-failure --no-tests=error || status=$?

# Escape the checkout path for LLVM's POSIX extended regular expressions.
root=$(printf '%s' "$PWD" | sed 's/[][(){}.^$*+?|\\]/\\&/g')
cd build-cov
raw=("$profiles"/*.profraw)
(( ${#raw[@]} )) || { echo "CTest produced no LLVM profiles" >&2; exit 1; }
"$profdata" merge -sparse "${raw[@]}" -o coverage.profdata
objects=()
for binary in tests/unit/*; do
    if [[ -f "$binary" && -x "$binary" ]]; then objects+=("-object=$binary"); fi
done
(( ${#objects[@]} )) || { echo "No unit-test binaries found" >&2; exit 1; }
args=("${objects[@]}" -instr-profile=coverage.profdata
    "-ignore-filename-regex=^$root/(build-cov/custom_includes|tests|include/utils/vendor)/|^/usr/")
"$cov" export "${args[@]}" -summary-only > coverage.json.tmp
mv coverage.json.tmp coverage.json
if [[ $mode == current ]]; then
    "$cov" export "${args[@]}" -format=lcov > lcov.info.tmp
    mv lcov.info.tmp lcov.info
    "$cov" show "${args[@]}" -format=html -output-dir=html \
        -show-line-counts-or-regions -show-expansions -show-branches=count
fi
exit "$status"
