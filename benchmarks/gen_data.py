"""Write the benchmark subjects: one per line, deterministic, ASCII.

    python gen_data.py [rows] [path]

URL-like strings and log lines, the shapes SQL regex workloads see. Both
bench_python.py and bench_cpp read the same file, so every engine sees the
same bytes.
"""

import random
import sys
from pathlib import Path

HOSTS = ["example.com", "www.example.org", "shop.example.net", "www.news.example.co.uk", "cdn.example.io"]
PATHS = ["index.html", "img/logo.png", "a/b/c", "search", "photo.jpeg", "anim.gif", "docs/v2/api"]
WORDS = ["the", "quick", "brown", "fox", "error", "Warn", "INFO", "request", "user", "timeout"]


def row(rng: random.Random) -> str:
    if rng.random() < 0.5:
        scheme = rng.choice(["http", "https"])
        url = f"{scheme}://{rng.choice(HOSTS)}/{rng.choice(PATHS)}"
        if rng.random() < 0.6:
            params = [f"x={rng.randrange(100)}", f"id={rng.randrange(10**6)}", "utm=a  b"]
            rng.shuffle(params)
            url += "?" + "&".join(params[: rng.randrange(1, 4)])
        return url
    date = f"{rng.randrange(2000, 2027)}-{rng.randrange(1, 13):02d}-{rng.randrange(1, 29):02d}"
    words = " ".join(rng.choice(WORDS) for _ in range(rng.randrange(3, 12)))
    spaces = " " * rng.randrange(1, 4)
    return f"{date}{spaces}{words}\t{rng.randrange(10**5)}ms"


def main() -> None:
    rows = int(sys.argv[1]) if len(sys.argv) > 1 else 200_000
    path = Path(sys.argv[2]) if len(sys.argv) > 2 else Path(__file__).parent / "data" / "subjects.txt"
    path.parent.mkdir(parents=True, exist_ok=True)
    rng = random.Random(20261208)
    lines = [row(rng) for _ in range(rows)]
    path.write_text("\n".join(lines) + "\n", encoding="ascii")
    print(f"wrote {rows} rows, {path.stat().st_size} bytes to {path}")


if __name__ == "__main__":
    main()
