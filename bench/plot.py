#!/usr/bin/env python3
"""Render benchmark charts from bench_compare output.

Writes the README chart to <outdir>/tick_latency.svg and one chart per
benchmark group to <outdir>/charts/.

usage: python3 bench/plot.py bench/results/latest.csv bench/results
"""
import csv
import os
import sys

from plotting.group_charts import group_charts
from plotting.tick_latency import tick_latency_chart


def main(src: str, outdir: str) -> None:
    with open(src) as f:
        rows = list(csv.DictReader(f))
    os.makedirs(f"{outdir}/charts", exist_ok=True)
    tick_latency_chart(rows, f"{outdir}/tick_latency.svg")
    group_charts(rows, f"{outdir}/charts")


if __name__ == "__main__":
    main(sys.argv[1], sys.argv[2])
