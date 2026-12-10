# Benchmarks

Scripts that compare tyran with other regex engines on the same subjects and the
same patterns. Results are in the [top-level README](../README.md#how-fast).

| file | what it is |
|---|---|
| `gen_data.py` | writes `data/subjects.txt`: URL-like strings and log lines, deterministic |
| `workloads.tsv` | the workloads, shared by both benchmarks: name, op, template, pattern |
| `bench_python.py` | tyran, `re`, `regex`, `google-re2` and PyArrow, called from Python |
| `bench_cpp.cpp`, `build_cpp.sh` | tyran, RE2, the Rust `regex` crate, PCRE2 (JIT) and `std::regex`, called from C++ |
| `rust_regex/` | the C interface `bench_cpp` uses to call the Rust `regex` crate |

## Run

```bash
python gen_data.py                  # 200,000 rows; `python gen_data.py 1000000` for more
```

From Python (tyran from the wheel, or from an opteryx-core checkout on `PYTHONPATH`):

```bash
pip install tyran regex google-re2 pyarrow
python bench_python.py --repeat 5
```

From C++ (needs an opteryx-core checkout, for tyran's sources and the RE2 it
vendors; the Rust `regex` crate is built and linked when `cargo` is on
`PATH`, and PCRE2 when `pkg-config` finds `libpcre2-8`):

```bash
OPTERYX_CORE=../../opteryx-core ./build_cpp.sh
./bench_cpp data/subjects.txt workloads.tsv 5
```

## How to read the output

- Each cell is the best of the repeats, in milliseconds, then input MB/s.
- Each engine's answers are checked against tyran's before it is timed. An
  engine that answers differently shows `DIFFERS` (the differing row is
  printed to stderr) and gets no time. An engine that cannot express a pattern
  shows `UNSUPPORTED`. An engine that is not installed is listed as such.
- In `bench_python.py`, tyran, `re`, `regex` and `re2` are called once per row
  from a Python loop, so the loop's cost is in their times. PyArrow runs over
  the whole column in C++ and does not pay it. `bench_cpp` has no Python in
  the loop and is the engine-against-engine comparison.
- Everything runs on one thread.
- The Rust `regex` crate is built with Unicode off (`RegexBuilder::unicode(false)`),
  so it matches bytes and `\d`, `\s`, `\w` and `(?i)` are ASCII, as in tyran.
  It is called once per row across the C interface, the same way as the
  other engines.
- `std::regex` has no inline flags or named groups, so `bench_cpp` maps a
  leading `(?i)` to its `icase` flag and drops group names.

## Add a workload

Add a line to `workloads.tsv`. Use `\1` to `\9` in templates; `bench_cpp`
rewrites them as `$1` to `$9` for PCRE2 and `std::regex`, and as `${1}` to
`${9}` for the Rust `regex` crate. An extract pattern
needs its group named `(?P<g>...)` for PyArrow.
