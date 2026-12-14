<p align="center"><img src="icon.png" alt="tyran" width="180"></p>

# tyran

A small regex engine written for SQL engines: RE2 syntax, RE2 answers, matched
over bytes, in linear time.

Tyran is the regex engine of [Opteryx](https://github.com/mabel-dev/opteryx-core)
and is developed in that repository, under
[`tyran/`](https://github.com/mabel-dev/opteryx-core/tree/main/tyran). Source
code and issue tracking are there. This repository holds the documentation and
the [release notes](https://github.com/mabel-dev/tyran/releases).

```bash
pip install tyran
```

Wheels are published for Python 3.11 to 3.14 on Linux (x86-64 and aarch64) and
macOS (arm64). There are no install dependencies.

Tyran itself is C++; the Python package is a thin layer over it. C++ projects
build tyran's sources in directly: see [Using tyran from C++](docs/cpp.md).

## A first look

```python
import tyran

# match and count
regex = tyran.Regex(tyran.compile(rb"\d+"))
regex.is_match(b"order 66")        # True
regex.count(b"1, 22, 333")         # 3

# replace every match
swap = tyran.Regex(tyran.compile(rb"(\d{4})-(\d{2})-(\d{2})", rb"\3/\2/\1"))
swap.replace(b"on 2026-12-08.")    # b"on 08/12/2026."

# extract a group of the first match
host = tyran.Regex(tyran.compile(rb"^https?://(?:www\.)?([^/]+)/"))
host.extract(b"https://example.com/", 1)   # b"example.com"
```

## What it is

- **RE2 syntax, RE2 answers.** Patterns are parsed by RE2's parser, and the
  match is the one RE2 would give: leftmost, first alternative wins, greedy
  unless written lazy. RE2's matchers are not used; tyran runs the pattern
  itself. It is tested against RE2 pattern by pattern.
- **Bytes.** Patterns and subjects are `bytes`. `.` is one byte and a class
  member is one byte. Text is matched as its UTF-8 bytes.
- **Linear time.** There is no backtracking, so no pattern can take
  exponential time on a hostile subject.
- **Compiled once.** A pattern, and optionally a replacement template, is
  compiled into a program: a plain `bytes` blob that can be stored, shipped
  and run later. The compiler picks how the program runs and tells you which
  way it chose.

## What it is not

- No lookahead or lookbehind.
- No backreferences in patterns, and no possessive quantifiers.
- No Unicode classes (`\p{...}`), no Unicode case folding, and no non-ASCII
  character inside `[...]`.

A pattern tyran will not run is refused when it is compiled, with a message
that names the reason. It is never run slowly or approximately instead.

## How fast

Milliseconds for 200,000 URL-like and log-line subjects (10.1 MB), best of 5,
one thread; smaller is better. Every engine gave the same answers as tyran
(`std::regex` cannot express `(?m)`).

From C++, engine against engine:

| workload | pattern | tyran | RE2 | Rust `regex` | `std::regex` |
|---|---|---:|---:|---:|---:|
| replace | `www\.` | 12.8 | 13.2 | **8.3** | 312.5 |
| match | `quick` | 2.7 | 6.2 | **2.3** | 243.4 |
| replace | `[0-9]+` | **21.6** | 49.8 | 28.7 | 598.1 |
| replace | `\s+` | **28.7** | 64.7 | 37.9 | 572.1 |
| extract | `^https?://(?:www\.)?(?P<g>[^/]+)/` | **12.8** | 19.9 | 15.6 | 475.0 |
| extract | `[?&]id=(?P<g>[^&]*)` | 10.0 | 17.7 | **7.0** | 598.8 |
| replace | `(\d{4})-(\d{2})-(\d{2})` → `\3/\2/\1` | **22.7** | 31.4 | 23.1 | 697.8 |
| count | `(?i)error\|warn` | 13.5 | 22.3 | **10.7** | 567.9 |
| match | `\.(?:png\|jpe?g\|gif)$` | 5.3 | 3.9 | **1.8** | 466.8 |
| count | `\b[a-z]+\b` | 30.2 | 72.8 | **29.0** | 629.7 |
| match | `(?m)^https?://` | **4.0** | 12.3 | 4.7 | — |

From Python, called once per subject:

| workload | pattern | tyran | `re` |
|---|---|---:|---:|
| replace | `www\.` | **8.2** | 18.7 |
| match | `quick` | **4.6** | 12.1 |
| replace | `[0-9]+` | **19.0** | 101.0 |
| replace | `\s+` | **26.5** | 135.3 |
| extract | `^https?://(?:www\.)?(?P<g>[^/]+)/` | **19.6** | 20.3 |
| extract | `[?&]id=(?P<g>[^&]*)` | **13.5** | 36.7 |
| replace | `(\d{4})-(\d{2})-(\d{2})` → `\3/\2/\1` | **16.0** | 106.4 |
| count | `(?i)error\|warn` | **16.0** | 132.5 |
| match | `\.(?:png\|jpe?g\|gif)$` | **7.2** | 15.7 |
| count | `\b[a-z]+\b` | **38.1** | 179.5 |
| match | `(?m)^https?://` | **6.1** | 28.1 |

Apple M5 Pro, macOS 26.6, Apple clang 21, RE2 as vendored in opteryx-core,
Rust `regex` 1.13.2 with Unicode off, Python 3.14; 2026-12-10. PCRE2 10.49 with JIT,
a backtracking engine without tyran's linear-time guarantee, is also in the C++
benchmark: it is faster than tyran on six of these eleven, level on `[0-9]+`,
`\s+` and `(?m)^https?://`, and slower on `quick` and the suffix match. The scripts, and how
to run them, are in [benchmarks](benchmarks/README.md).

## Documentation

- [Using tyran](docs/usage.md) — compiling, matching, counting, replacing,
  extracting, searching, and execution tiers.
- [Pattern syntax](docs/syntax.md) — what is accepted, what is refused, and
  what matching over bytes means for text.
- [Using tyran from C++](docs/cpp.md) — the sources to build, and the C++ API.
- [Benchmarks](benchmarks/README.md) — scripts comparing tyran with other
  regex engines from Python and from C++.

## Licence

Apache 2.0. The wheel includes RE2's parser, which is BSD 3-Clause licensed by
The RE2 Authors; the notices ship inside the wheel.
