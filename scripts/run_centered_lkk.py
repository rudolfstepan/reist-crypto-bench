"""Measure signed centered reductions with a common, precomputed runtime modulus."""

import argparse
import csv
import hashlib
import io
import itertools
import json
import platform
import statistics
import subprocess
from collections import Counter
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
MODULI = (1, 256, 257, 12289, 1000003, 1000000007, 2147483647)
PATTERNS = ("canonical", "sum", "mixed", "wide", "product16")
METHODS = ("percent", "lkk", "shifted", "direct", "adaptive", "adaptive_direct",
           "signed_lkk", "post_center")


def summarize(rows):
    groups = {}
    for row in rows:
        key = (int(row["modulus"]), row["pattern"])
        groups.setdefault(key, []).append(row)
    if set(groups) != set(itertools.product(MODULI, PATTERNS)):
        raise ValueError("incomplete case matrix")
    results = []
    for (b, pattern), case in groups.items():
        methods = list(METHODS)
        if pattern in ("canonical", "sum"):
            methods.append("static_reist")
        n = len(methods)
        times = {key: [] for key in methods}
        positions = Counter()
        pairs = Counter()
        if len(case) != 2 * n * n:
            raise ValueError("incomplete trial matrix")
        counts = {tuple(int(r[k]) for k in ("unchanged", "corrected", "general")) for r in case}
        if len(counts) != 1:
            raise ValueError("inconsistent path counts")
        unchanged, corrected, general = counts.pop()
        if min(unchanged, corrected, general) < 0 or unchanged + corrected + general != 65536:
            raise ValueError("invalid path counts")
        if (n > len(METHODS) and general) or (pattern == "canonical" and corrected):
            raise ValueError("invalid static range")
        for i, row in enumerate(case):
            trial, pos = divmod(i, n)
            method = row["method"]
            ns = int(row["ns"])
            if (int(row["trial"]), int(row["position"])) != (trial, pos):
                raise ValueError("bad trial order")
            if ns <= 0 or int(row["n"]) != 65536 or int(row["passes"]) != 32:
                raise ValueError("invalid measurement")
            if method not in times or len(times[method]) != trial:
                raise ValueError("duplicate or unknown method")
            times[method].append(ns / (65536 * 32))
            positions[method, pos] += 1
            if pos:
                pairs[case[i - 1]["method"], method] += 1
        if len(positions) != n * n or len(pairs) != n * (n - 1):
            raise ValueError("missing positions or transitions")
        if set(positions.values()) != {2} or set(pairs.values()) != {2}:
            raise ValueError("unbalanced measurements")
        for method, samples in times.items():
            ratios = [a / b_time for a, b_time in zip(times["direct"], samples)]
            q1, median, q3 = statistics.quantiles(ratios, method="inclusive")
            results.append(dict(
                modulus=b, pattern=pattern, method=method, unchanged=unchanged,
                corrected=corrected, general=general, ns_per_value=statistics.median(samples),
                direct_over_method_q1=q1, direct_over_method_median=median,
                direct_over_method_q3=q3, short_trial=min(samples) * 65536 * 32 < 100000,
            ))
    return results


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("binary", type=Path)
    parser.add_argument("output", type=Path)
    args = parser.parse_args()
    args.output.mkdir(parents=True, exist_ok=False)
    binary = args.binary.resolve()
    data = subprocess.check_output([str(binary)])
    (args.output / "trials.csv").write_bytes(data)
    results = summarize(csv.DictReader(io.StringIO(data.decode("ascii"))))
    with (args.output / "summary.csv").open("w", newline="", encoding="utf8") as handle:
        writer = csv.DictWriter(handle, fieldnames=results[0])
        writer.writeheader()
        writer.writerows(results)
    files = [
        ROOT / "src/bench_centered_lkk.cpp", ROOT / "src/centered_lkk.hpp",
        ROOT / "src/paper_addition.hpp", ROOT / "tests/test_centered_lkk.cpp",
        ROOT / "CMakeLists.txt", Path(__file__), binary.parent / "compile_commands.json",
    ]
    for file in files:
        (args.output / file.name).write_bytes(file.read_bytes())
    hashes = {p.name: hashlib.sha256(p.read_bytes()).hexdigest() for p in args.output.iterdir()}
    manifest = dict(host=platform.platform(), cpu=platform.processor(), files=hashes,
                    binary_sha256=hashlib.sha256(binary.read_bytes()).hexdigest())
    (args.output / "manifest.json").write_text(json.dumps(manifest, indent=2), encoding="utf8")
    print(f"Verified {len(results)} grouped measurements in 35 cases.")


if __name__ == "__main__":
    main()
