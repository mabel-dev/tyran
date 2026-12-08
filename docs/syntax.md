# Pattern syntax

Tyran accepts what RE2 accepts when matching bytes, with Perl-style flags.

## Accepted

| | |
|---|---|
| Literals | any character; a non-ASCII literal is matched as its UTF-8 bytes |
| Any byte | `.` (not a newline unless `(?s)`), `\C` |
| Classes | `[abc]`, `[a-z]`, `[^abc]` |
| Shorthand classes | `\d \w \s` and `\D \W \S`, ASCII meaning |
| POSIX classes | `[[:alpha:]]`, `[[:digit:]]` and the rest, ASCII meaning |
| Anchors | `^ $` (start and end of the subject; of a line under `(?m)`), `\A`, `\z` |
| Word boundaries | `\b`, `\B`, ASCII meaning |
| Repetition | `*`, `+`, `?`, `{n}`, `{n,}`, `{n,m}` |
| Lazy repetition | `*?`, `+?`, `??`, `{n,m}?` |
| Alternation | `a\|b` — the first alternative that matches wins |
| Groups | `(...)`, `(?:...)`, `(?P<name>...)` (groups are referred to by number) |
| Flags | `(?i)` ASCII case-insensitive, `(?s)` dot matches newline, `(?m)` multi-line, `(?U)` swap greedy and lazy |
| Escapes | `\n`, `\t`, `\xHH`, `\Q...\E` |

There is no flags argument: flags are written in the pattern.

## Refused

`tyran.compile` raises `ValueError` for:

- Lookahead and lookbehind: `(?=...)`, `(?!...)`, `(?<=...)`, `(?<!...)`.
- Backreferences in the pattern: `(a)\1`.
- Possessive quantifiers: `a++`.
- Unicode classes: `\p{...}`, `\P{...}`.
- A non-ASCII character inside `[...]`. It is several bytes, and a class
  member is one byte.
- `(?i)` on a pattern that has non-ASCII characters. Case folding is ASCII
  only.
- Repeat counts over 1000, and patterns that compile to a very large program.

## Matching is over bytes

Tyran matches bytes, not characters. For ASCII text there is no difference.
For other text, matched as UTF-8:

- A non-ASCII literal outside a class works as expected: `é` matches `é`.
- `.` matches one byte, so it takes two `.` to match `é`. `.` and `[^x]` can
  match half of a multi-byte character.
- `(?i)` does not fold `É` and `é`.
- `\w`, `\d`, `\s` and `\b` know ASCII only: `é` is not a word character.

## Which match

The match is the one RE2 gives:

- The leftmost match is found first.
- Among matches starting at the same place, the first alternative wins:
  `a|ab` against `ab` matches `a`.
- Repetition is greedy unless written lazy: `<.*>` against `<a><b>` matches
  all of it, `<.*?>` matches `<a>`.
- `^` is judged against the whole subject. Replacing `^a` in `aaa` replaces
  the first `a` only.
