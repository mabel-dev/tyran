#!/bin/bash
# Build ./bench_cpp from an opteryx-core checkout.
#
#   OPTERYX_CORE=/path/to/opteryx-core ./build_cpp.sh    (default: ../../opteryx-core)
#
# Links tyran and the full RE2 vendored in opteryx-core (third_party/re2, the
# standalone release without abseil). The Rust regex crate (rust_regex/) is
# built and linked when cargo is on PATH, and PCRE2 when pkg-config finds
# libpcre2-8; without either, the binary says it was built without it.
set -euo pipefail

HERE="$(cd "$(dirname "$0")" && pwd)"
CORE="$(cd "${OPTERYX_CORE:-${HERE}/../../opteryx-core}" && pwd)"
CXX="${CXX:-clang++}"
RE2="${CORE}/third_party/re2"

SOURCES=(
  "${HERE}/bench_cpp.cpp"
  "${CORE}/tyran/src/program.cpp"
  "${CORE}/tyran/src/matcher.cpp"
  "${CORE}/tyran/src/compile.cpp"
)
for f in bitstate compile dfa nfa onepass parse perl_groups prog re2 regexp simplify \
         stringpiece tostring unicode_casefold unicode_groups; do
  SOURCES+=("${RE2}/re2/${f}.cc")
done
SOURCES+=("${RE2}/util/rune.cc" "${RE2}/util/strutil.cc")

FLAGS=(-std=c++20 -O3 -DNDEBUG -I"${CORE}/tyran/include" -I"${RE2}" -pthread)
if command -v cargo >/dev/null; then
  MANIFEST="${HERE}/rust_regex/Cargo.toml"
  cargo build --release --quiet --manifest-path "${MANIFEST}"
  # the system libraries the static library needs, as rustc reports them
  NATIVE="$(cargo rustc --release --quiet --manifest-path "${MANIFEST}" -- --print native-static-libs 2>&1 \
            | sed -n 's/.*native-static-libs: //p' | tail -1)"
  FLAGS+=(-DTYRAN_BENCH_RUST "${HERE}/rust_regex/target/release/librust_regex_bench.a" ${NATIVE})
  echo "Rust regex: $(grep -A1 '^name = "regex"$' "${HERE}/rust_regex/Cargo.lock" | sed -n 's/version = "\(.*\)"/\1/p')"
else
  echo "Rust regex: cargo not found; bench_cpp is built without it"
fi
if pkg-config --exists libpcre2-8 2>/dev/null; then
  FLAGS+=(-DTYRAN_BENCH_PCRE2 $(pkg-config --cflags --libs libpcre2-8))
  echo "PCRE2: $(pkg-config --modversion libpcre2-8)"
else
  echo "PCRE2: not found by pkg-config; bench_cpp is built without it"
fi

echo "tyran and RE2 from ${CORE}"
"${CXX}" "${FLAGS[@]}" "${SOURCES[@]}" -o "${HERE}/bench_cpp"
echo "built ${HERE}/bench_cpp"
