"""Compare tyran with other regex engines from Python.

    python gen_data.py                 # once: writes data/subjects.txt
    python bench_python.py [--repeat 5] [--data data/subjects.txt]

Engines: tyran, re (stdlib), regex (PyPI `regex`), re2 (PyPI `google-re2`) and
PyArrow (RE2 inside, run over the whole column). An engine that is not installed
is listed as such, never dropped silently.

Every engine's results are checked against tyran's before it is timed. An engine
that gives a different answer is reported as DIFFERS, with the first row where it
differs, and gets no time: timing different work is not a comparison.

Read the numbers with two things in mind:
- tyran, re, regex and re2 are called once per row from a Python loop, so the
  loop's cost is in their times. PyArrow runs over the whole column in C++, so it
  is not. For engine-against-engine numbers without Python, use bench_cpp.
- Time is the best of --repeat runs; MB/s is input bytes per second.
"""

import argparse
import importlib
import importlib.metadata
import importlib.util
import sys
import time
from pathlib import Path

HERE = Path(__file__).parent


def load_workloads(path):
    workloads = []
    for line in path.read_text(encoding="utf8").splitlines():
        if not line or line.startswith("#"):
            continue
        name, op, template, pattern = line.split("\t")
        workloads.append((name, op, pattern.encode(), template.encode()))
    return workloads


# ── engines: each returns a function subjects -> results ──────────────────────
# Results are normalised so engines can be compared: match -> bools, count ->
# ints, replace -> bytes, extract -> bytes or None (no match, or group unused).


def tyran_engine(op, pattern, template):
    import tyran

    regex = tyran.Regex(tyran.compile(pattern, template if op == "replace" else None))
    if op == "match":
        return lambda rows: [regex.is_match(s) for s in rows]
    if op == "count":
        return lambda rows: [regex.count(s) for s in rows]
    if op == "replace":
        return lambda rows: [regex.replace(s) for s in rows]
    return lambda rows: [regex.extract(s, 1) for s in rows]


def re_like_engine(module_name):
    def build(op, pattern, template):
        module = importlib.import_module(module_name)
        regex = module.compile(pattern)
        if op == "match":
            return lambda rows: [regex.search(s) is not None for s in rows]
        if op == "count":
            return lambda rows: [sum(1 for _ in regex.finditer(s)) for s in rows]
        if op == "replace":
            return lambda rows: [regex.sub(template, s) for s in rows]

        def extract(rows):
            out = []
            for s in rows:
                m = regex.search(s)
                out.append(None if m is None else m.group(1))
            return out

        return extract

    return build


def pyarrow_engine(op, pattern, template):
    import pyarrow
    import pyarrow.compute as pc

    text = pattern.decode()

    def run(rows):
        array = pyarrow.array(rows, type=pyarrow.binary())
        if op == "match":
            return pc.match_substring_regex(array, pattern=text).to_pylist()
        if op == "count":
            return pc.count_substring_regex(array, pattern=text).to_pylist()
        if op == "replace":
            return pc.replace_substring_regex(array, pattern=text, replacement=template.decode()).to_pylist()
        return [None if r is None else r["g"] for r in pc.extract_regex(array, pattern=text).to_pylist()]

    return run


# (label, module, distribution on PyPI, builder); `re` ships with Python.
ENGINES = [
    ("tyran", "tyran", "tyran", tyran_engine),
    ("re", "re", None, re_like_engine("re")),
    ("regex", "regex", "regex", re_like_engine("regex")),
    ("re2", "re2", "google-re2", re_like_engine("re2")),
    ("pyarrow", "pyarrow", "pyarrow", pyarrow_engine),
]


def installed(module_name):
    return importlib.util.find_spec(module_name) is not None


def best_of(fn, rows, repeat):
    best = float("inf")
    for _ in range(repeat):
        start = time.perf_counter()
        fn(rows)
        best = min(best, time.perf_counter() - start)
    return best


def main():
    parser = argparse.ArgumentParser(description=__doc__.split("\n\n")[0])
    parser.add_argument("--data", type=Path, default=HERE / "data" / "subjects.txt")
    parser.add_argument("--workloads", type=Path, default=HERE / "workloads.tsv")
    parser.add_argument("--repeat", type=int, default=5)
    args = parser.parse_args()

    if not args.data.exists():
        sys.exit(f"no data at {args.data}: run gen_data.py first")
    rows = args.data.read_bytes().splitlines()
    megabytes = sum(len(r) for r in rows) / 1e6

    import tyran

    print(f"python {sys.version.split()[0]}, tyran from {tyran.__file__}")
    print(f"{len(rows)} rows, {megabytes:.1f} MB, best of {args.repeat}")
    versions = {d.metadata["Name"].lower(): d.version for d in importlib.metadata.distributions()}
    available = []
    for label, module_name, dist, build in ENGINES:
        if installed(module_name):
            version = "stdlib" if dist is None else versions.get(dist, "not installed as a package")
            print(f"  {label:8} {version}")
            available.append((label, build))
        else:
            print(f"  {label:8} not installed")
    print()

    header = f"{'workload':14} {'op':8}" + "".join(f"{label:>16}" for label, _ in available)
    print(header + "   (ms, MB/s)")
    for name, op, pattern, template in load_workloads(args.workloads):
        expected = tyran_engine(op, pattern, template)(rows)
        cells = []
        for label, build in available:
            fn = build(op, pattern, template)  # an engine that refuses a pattern stops the run
            actual = fn(rows)
            if actual != expected:
                row = next(i for i, (a, e) in enumerate(zip(actual, expected)) if a != e)
                cells.append(f"{'DIFFERS':>16}")
                print(f"  {label} {name}: row {row} {rows[row]!r}: {actual[row]!r} != tyran {expected[row]!r}", file=sys.stderr)
                continue
            seconds = best_of(fn, rows, args.repeat)
            cells.append(f"{seconds * 1e3:9.1f} {megabytes / seconds:6.0f}")
        print(f"{name:14} {op:8}" + "".join(cells))


if __name__ == "__main__":
    main()
