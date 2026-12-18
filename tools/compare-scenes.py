"""Compare two local builds of tools/benchmark.cpp on the same host."""

import argparse
import csv
from pathlib import Path
from statistics import median
import subprocess
from tempfile import TemporaryDirectory


def render(binary):
    with TemporaryDirectory() as directory:
        output = Path(directory) / "build"
        output.mkdir()
        subprocess.run([binary.resolve()], cwd=directory, stdout=subprocess.DEVNULL, check=True)
        with (output / "benchmark.tsv").open() as stream:
            rows = list(csv.DictReader(stream, delimiter="\t"))
        if len(rows) != 104 or len({row["command"] for row in rows}) != 104:
            raise SystemExit("Expected 104 distinct library scenes")
        return rows


def main():
    cli = argparse.ArgumentParser(description=__doc__)
    cli.add_argument("reference", type=Path)
    cli.add_argument("candidate", type=Path, nargs="?", default=Path("build/benchmark"))
    cli.add_argument("--rounds", type=int, default=6)
    args = cli.parse_args()
    if args.rounds < 1:
        cli.error("Specify at least one round")
    baseline, times, totals = {}, [{}, {}], [[], []]
    for n in range(args.rounds):
        for i in (n % 2, 1 - n % 2):
            rows = render((args.reference, args.candidate)[i])
            for row in rows:
                name = row["command"]
                fingerprint = (row["frames"], row["pcm_hash"])
                if i == 0 and n == 0:
                    baseline[name] = fingerprint
                if fingerprint != baseline.get(name):
                    raise SystemExit(f"PCM or length changed for {name} in round {n + 1}")
                times[i].setdefault(name, []).append(float(row["cpu_s"]))
            totals[i].append(sum(float(row["cpu_s"]) for row in rows))
    before, after = map(median, totals)
    print(f"104 matching scenes, {args.rounds} rounds. Median CPU {before:.4f} -> {after:.4f} s ({after/before-1:+.1%})")
    with Path("build/comparison.tsv").open("w") as stream:
        out = csv.writer(stream, delimiter="\t", lineterminator="\n")
        out.writerow(["command", "frames", "pcm_hash", "reference_s", "candidate_s", "change_pct"])
        for name, fingerprint in baseline.items():
            a, b = (median(run[name]) for run in times)
            out.writerow([name, *fingerprint, a, b, round(100 * (b/a - 1), 2)])


if __name__ == "__main__":
    main()
