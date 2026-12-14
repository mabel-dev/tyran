# Using tyran

Tyran has two steps. `tyran.compile` turns a pattern into a program, and
`tyran.Regex` runs a program against subjects. Patterns, replacements and
subjects are all `bytes`.

```python
import tyran

program = tyran.compile(rb"\d+")     # bytes
regex = tyran.Regex(program)
```

The program is a plain `bytes` blob. It can be stored or sent elsewhere and
run later; `tyran.Regex` checks a blob before running it and raises
`ValueError` for one that is malformed.

A `Regex` is not thread-safe: use one per thread. The program can be shared.

## Match

`is_match(subject)` is true when the pattern matches anywhere in the subject.
Anchor the pattern with `^` and `$` to match the whole subject.

```python
tyran.Regex(tyran.compile(b"(?i)select")).is_match(b"SELECT 1")   # True
```

## Count

`count(subject)` is the number of non-overlapping matches, left to right.

```python
tyran.Regex(tyran.compile(b"<.*?>")).count(b"<a><b>")   # 2
tyran.Regex(tyran.compile(b"<.*>")).count(b"<a><b>")    # 1
```

## Replace

Give `compile` a replacement template as well, and `replace(subject)` replaces
every non-overlapping match, left to right. When nothing matches, the subject
is returned unchanged.

```python
squeeze = tyran.Regex(tyran.compile(rb"\s+", b" "))
squeeze.replace(b"a  b\t\nc")   # b"a b c"
```

In the template:

| written | means |
|---|---|
| `\0` | the whole match |
| `\1` to `\9` | a capture group |
| `\\` | a backslash |
| `$1` | the plain text `$1` |

Any other backslash sequence, or a group number the pattern does not have, is
refused by `compile`. A group the match did not use inserts nothing.

Empty matches are replaced the way RE2 replaces them: replacing `x*` with `-`
turns `abc` into `-a-b-c-`.

Calling `replace` on a program compiled without a template raises `ValueError`.

## Extract

`extract(subject, group=0)` returns the bytes of one group of the first match;
group 0 is the whole match. It returns `None` when there is no match, or when
the match did not use that group, so no match and an empty match can be told
apart.

```python
query = tyran.Regex(tyran.compile(rb"[?&]id=([^&]*)"))
query.extract(b"/p?x=1&id=7&y=2", 1)   # b"7"

either = tyran.Regex(tyran.compile(b"(a)|(b)"))
either.extract(b"xbz", 1)              # None: the match used group 2
```

`group_count` is the number of capture groups in the pattern. Asking for a
group beyond it raises `ValueError`.

## Search and find all

`search(subject)` returns where the first match is, and `findall(subject)`
where every non-overlapping match is, left to right. Each match is a tuple of
`(begin, end)` offsets, one per group: group 0 is the whole match, and a group
the match did not use is `None`. `search` returns `None` when nothing matches;
`findall` returns an empty list.

```python
pairs = tyran.Regex(tyran.compile(rb"(\w+)=(\d+)?"))
pairs.search(b"a=1 b=")    # ((0, 3), (0, 1), (2, 3))
pairs.findall(b"a=1 b=")   # [((0, 3), (0, 1), (2, 3)), ((4, 6), (4, 5), None)]
```

Slice the subject for the bytes:

```python
subject = b"a=1 b="
[subject[m[1][0]:m[1][1]] for m in pairs.findall(subject)]   # [b"a", b"b"]
```

`findall` returns the matches `count` counts and `replace` replaces, so empty
matches follow RE2: an empty match directly after a match is skipped.
`x*` on `x` is one match, where Python's `re.findall` gives two.

## Execution tiers

The compiler picks one way to run each pattern and records it in the program.
`Regex.tier` reports the choice, so a slower path is never hidden.

| tier | patterns | example |
|---|---|---|
| `literal` | no metacharacters | `www\.` |
| `class-run` | one byte class, or one class repeated with `+` | `[0-9]+`, `\s+` |
| `general` | everything else | `(\d{4})-(\d{2})` |

Every tier gives the same answer. The `literal` and `class-run` tiers are
faster ways of finding the next match; the `general` tier handles any accepted
pattern, including captures and lazy quantifiers, in time linear in the
subject.

```python
tyran.Regex(tyran.compile(rb"\s+")).tier   # "class-run"
```

## Refusals

`compile` raises `ValueError` for a pattern or template it will not run, and
the message names the reason:

```python
tyran.compile(b"(?=a)")
# ValueError: invalid regular expression: invalid perl operator: (?=

tyran.compile(b"a", rb"\1")
# ValueError: the replacement refers to group \1 but the pattern has only 0 capture group(s)
```

See [Pattern syntax](syntax.md) for what is accepted.
