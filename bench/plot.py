#!/usr/bin/env python3
"""Render benchmark charts from bench_compare output.

Writes the README chart to <output_directory>/tick_latency.svg and one chart per
benchmark group to <output_directory>/charts/.

usage: python3 bench/plot.py bench/results/latest.csv bench/results
"""
import csv
import os
import sys

from plotting.group_charts import group_charts
from plotting.tick_latency import tick_latency_chart


def main(source: str, output_directory: str) -> None:
    with open(source) as file:
        rows = list(csv.DictReader(file))

    os.makedirs(f"{output_directory}/charts", exist_ok=True)

    tick_latency_chart(rows, f"{output_directory}/tick_latency.svg")
    group_charts(rows, f"{output_directory}/charts")


if __name__ == "__main__":
    main(sys.argv[1], sys.argv[2])
