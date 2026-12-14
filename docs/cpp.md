# Using tyran from C++

Tyran is a C++ library; the Python package is a thin layer over it. There is no
packaged C++ library yet (no CMake target, no headers in the wheel): you build
tyran's sources into your own project, from
[`opteryx-core`](https://github.com/mabel-dev/opteryx-core).

## Two halves

| half | sources | depends on |
|---|---|---|
| runtime: run a program | `tyran/src/program.cpp`, `tyran/src/matcher.cpp` | the C++ standard library only |
| compiler: pattern to program | `tyran/src/compile.cpp` + RE2's parser (below) | the vendored RE2 in `third_party/re2` |

A program that only runs patterns compiled elsewhere needs the runtime half
alone. The compiler uses RE2's parser and nothing else of RE2:

```
third_party/re2/re2/parse.cc         third_party/re2/re2/regexp.cc
third_party/re2/re2/simplify.cc      third_party/re2/re2/tostring.cc
third_party/re2/re2/perl_groups.cc   third_party/re2/re2/unicode_casefold.cc
third_party/re2/re2/unicode_groups.cc third_party/re2/re2/stringpiece.cc
third_party/re2/util/rune.cc         third_party/re2/util/strutil.cc
```

Include directories: `tyran/include`, and for the compiler `third_party/re2`.
Tyran is built as C++20.

## Example

```cpp
#include <cstdio>
#include <string>
#include <string_view>

#include "tyran/compile.h"
#include "tyran/matcher.h"
#include "tyran/program.h"

int main() {
    // Compile once: pattern and replacement template to a program blob.
    std::string_view replacement = R"(\3/\2/\1)";
    std::string blob, error;
    if (!tyran::compile(R"((\d{4})-(\d{2})-(\d{2}))", &replacement, blob, error)) {
        std::fprintf(stderr, "refused: %s\n", error.c_str());
        return 1;
    }

    // Decode once. The Program must outlive every Matcher that uses it.
    tyran::Program program;
    if (!tyran::decode(reinterpret_cast<const uint8_t*>(blob.data()), blob.size(), program,
                       error)) {
        std::fprintf(stderr, "bad blob: %s\n", error.c_str());
        return 1;
    }

    // One Matcher per thread: it owns its scratch memory.
    tyran::Matcher matcher(program);
    std::string_view subject = "on 2026-12-08.";
    const auto* bytes = reinterpret_cast<const uint8_t*>(subject.data());

    std::string out;
    if (!matcher.replace_all(bytes, subject.size(), out)) {
        out = subject; // nothing matched: the answer is the subject itself
    }
    std::printf("%s\n", out.c_str());                                     // on 08/12/2026.
    std::printf("%zu\n", matcher.count(bytes, subject.size()));           // 1

    size_t begin = 0, size = 0;
    if (matcher.extract(bytes, subject.size(), 1, begin, size) && begin != tyran::kNoPosition) {
        std::printf("%.*s\n", static_cast<int>(size), subject.data() + begin); // 2026
    }
    return 0;
}
```

## API

`tyran/compile.h`

- `bool compile(std::string_view pattern, const std::string_view* replacement,
  std::string& blob, std::string& error)` — compiles a pattern, and a
  replacement template or `nullptr`, into a program blob. Returns false with a
  readable `error` when the pattern or template is refused.

`tyran/program.h`

- `bool decode(const uint8_t* blob, size_t size, Program& out, std::string&
  error)` — decodes and validates a blob. A blob that fails validation is
  refused, so the matcher never runs a malformed program. `Program::tier`
  and `Program::group_count` say how it runs and how many groups it has.

`tyran/matcher.h` — `Matcher(const Program&)`, then per subject
(`const uint8_t*`, length):

- `is_match` — true when the pattern matches anywhere.
- `count` — the number of non-overlapping matches.
- `replace_all(subject, length, out)` — appends the result to `out`. Returns
  false, leaving `out` alone, when nothing matched.
- `extract(subject, length, group, begin, size)` — the first match's group.
  False when there is no match; true with `begin == kNoPosition` when the
  match did not use the group.
- `search(subject, length, caps)` — the first match with every group: fills
  the `std::vector<size_t>` `caps` with `2 * (group_count + 1)` slots, the
  bounds of group g at `caps[2g]` and `caps[2g + 1]`, `kNoPosition` for a group
  the match did not use. False when there is no match.
- `find_all(subject, length, spans)` — every non-overlapping match, the ones
  `count` counts: appends each match's `2 * (group_count + 1)` slots to the
  `std::vector<size_t>` `spans`, laid out as `search`'s. Returns the number of
  matches.
- `find(subject, length, start, caps, slot_count)` — the leftmost match at or
  after `start`, with group bounds in `caps`.

Matching is linear in the subject length and allocates nothing per call once
the matcher has warmed up. The answers are the same as from Python; see
[Pattern syntax](syntax.md).
