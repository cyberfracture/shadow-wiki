"""Time and verify cold CLI operations on a generated Markdown library."""

import argparse
import statistics
import subprocess
import tempfile
import time
from pathlib import Path


def generate(folder, count):
    for index in range(count):
        following = (index + 1) % count
        page = (
            f"# Entry {index}\n\n## Observations\n\n"
            f"Marker{index:08d} beside a tide pool.\n\n"
            f"[Continue]({following}.md#observations)\n"
        )
        (folder / f"{index}.md").write_text(page, encoding="utf-8")


def measure(command, runs, expected):
    times = []
    for _ in range(runs):
        start = time.perf_counter()
        result = subprocess.run(command, check=True, capture_output=True, encoding="utf-8")
        times.append(time.perf_counter() - start)
        if expected not in result.stdout:
            raise RuntimeError(f"Expected {expected!r}, got {result.stdout[:250]!r}")
    return statistics.median(times)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--reader", required=True, type=Path)
    parser.add_argument("--pages", default=1000, type=int)
    parser.add_argument("--runs", default=3, type=int)
    args = parser.parse_args()
    if min(args.pages, args.runs) < 1:
        parser.error("Provide positive page and run counts")
    build = Path(__file__).resolve().parents[1] / "build"
    build.mkdir(exist_ok=True)
    with tempfile.TemporaryDirectory(dir=build) as folder:
        generate(Path(folder), args.pages)
        reader = [args.reader.resolve(), folder]
        last = args.pages - 1
        check = measure([*reader, "--check"], args.runs, f"Pages {args.pages} · Findings 0")
        search = measure([*reader, "--search", f"Marker{last:08d}"], args.runs,
                         f"book/{last}.md#observations")
        print(f"{args.pages} pages, {args.runs} runs, median seconds")
        print(f"Check {check:.3f}    Search {search:.3f}")


if __name__ == "__main__":
    main()
