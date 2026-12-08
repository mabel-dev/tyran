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

## Documentation

- [Using tyran](docs/usage.md) — compiling, matching, counting, replacing,
  extracting, and execution tiers.
- [Pattern syntax](docs/syntax.md) — what is accepted, what is refused, and
  what matching over bytes means for text.
- [Using tyran from C++](docs/cpp.md) — the sources to build, and the C++ API.
- [Benchmarks](benchmarks/README.md) — scripts comparing tyran with other
  regex engines from Python and from C++.

## Licence

Apache 2.0. The wheel includes RE2's parser, which is BSD 3-Clause licensed by
The RE2 Authors; the notices ship inside the wheel.
