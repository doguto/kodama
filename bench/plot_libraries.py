#!/usr/bin/env python3
"""Render library comparison charts from bench_libraries and py_trees_benchmark.py output.

Takes the per-case median over all given CSVs, writes it to <output_directory>/libraries/latest.csv,
the charts to <output_directory>/libraries/ and the README chart to <output_directory>/tick_latency.svg.

usage: python3 bench/plot_libraries.py bench/results run1.csv run2.csv ...
"""
import csv
import os
import statistics
import sys
from collections import defaultdict

from plotting.libraries import library_charts
from plotting.tick_latency import tick_latency_chart


def main(output_directory: str, sources) -> None:
    samples = defaultdict(list)
    for source in sources:
        with open(source) as file:
            for row in csv.DictReader(file):
                samples[(row["group"], row["label"], row["n"], row["engine"])].append(row)

    rows = [
        {
            "group": group,
            "label": label,
            "n": size,
            "engine": engine,
            "ns": f"{statistics.median(float(row['ns']) for row in runs):.1f}",
            "allocations": runs[0]["allocations"],
        }
        for (group, label, size, engine), runs in samples.items()
    ]

    os.makedirs(f"{output_directory}/libraries", exist_ok=True)
    with open(f"{output_directory}/libraries/latest.csv", "w", newline="") as file:
        writer = csv.DictWriter(file, fieldnames=["group", "label", "n", "engine", "ns", "allocations"])
        writer.writeheader()
        writer.writerows(rows)

    library_charts(rows, f"{output_directory}/libraries")
    tick_latency_chart(rows, f"{output_directory}/tick_latency.svg")


if __name__ == "__main__":
    main(sys.argv[1], sys.argv[2:])
