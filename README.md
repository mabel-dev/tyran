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

Milliseconds for 200,000 URL-like and log-line subjects (10.1 MB), best of
three runs of 5, one thread; smaller is better. Every engine gave the same answers as tyran
(`std::regex` cannot express `(?m)`).

From C++, engine against engine:

| workload | pattern | tyran | RE2 | Rust `regex` | `std::regex` |
|---|---|---:|---:|---:|---:|
| replace | `www\.` | 12.2 | 12.8 | **8.1** | 298.3 |
| match | `quick` | **2.2** | 5.9 | 2.3 | 239.8 |
| replace | `[0-9]+` | **20.2** | 46.6 | 28.0 | 605.6 |
| replace | `\s+` | **29.3** | 62.1 | 37.3 | 570.9 |
| extract | `^https?://(?:www\.)?(?P<g>[^/]+)/` | 15.7 | 19.1 | **14.8** | 476.9 |
| extract | `[?&]id=(?P<g>[^&]*)` | **3.4** | 16.9 | 6.7 | 581.6 |
| replace | `(\d{4})-(\d{2})-(\d{2})` → `\3/\2/\1` | **17.0** | 29.2 | 23.4 | 672.2 |
| count | `(?i)error\|warn` | 14.0 | 21.2 | **10.7** | 563.2 |
| match | `\.(?:png\|jpe?g\|gif)$` | 4.7 | 3.8 | **1.7** | 470.9 |
| count | `\b[a-z]+\b` | 29.2 | 71.6 | **28.4** | 632.9 |
| match | `(?m)^https?://` | **3.5** | 12.1 | 5.0 | — |

From Python, called once per subject:

| workload | pattern | tyran | `re` |
|---|---|---:|---:|
| replace | `www\.` | **7.3** | 17.7 |
| match | `quick` | **4.0** | 11.7 |
| replace | `[0-9]+` | **18.7** | 100.6 |
| replace | `\s+` | **27.9** | 134.4 |
| extract | `^https?://(?:www\.)?(?P<g>[^/]+)/` | 21.2 | **20.3** |
| extract | `[?&]id=(?P<g>[^&]*)` | **7.2** | 37.2 |
| replace | `(\d{4})-(\d{2})-(\d{2})` → `\3/\2/\1` | **13.9** | 106.1 |
| count | `(?i)error\|warn` | **15.5** | 131.5 |
| match | `\.(?:png\|jpe?g\|gif)$` | **6.7** | 15.7 |
| count | `\b[a-z]+\b` | **30.1** | 171.2 |
| match | `(?m)^https?://` | **5.5** | 28.3 |

tyran 0.2.1 built from source, Apple M5 Pro, macOS 26.6, Apple clang 21, RE2 as vendored in opteryx-core,
Rust `regex` 1.13.2 with Unicode off, Python 3.14; 2026-12-28. PCRE2 10.49 with JIT,
a backtracking engine without tyran's linear-time guarantee, is also in the C++
benchmark: it is faster than tyran on five of these eleven, within 10% on
`[0-9]+`, `\s+` and `(?m)^https?://`, and slower on `quick`, `[?&]id=` and the
suffix match. The scripts, and how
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
