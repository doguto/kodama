#!/usr/bin/env python3
"""Render the README chart from bench_compare output.

usage: python3 bench/plot.py bench/results/latest.csv bench/results/robocon_latency.svg
"""
import csv
import sys

import matplotlib

matplotlib.use("Agg")
import matplotlib.pyplot as plt
import matplotlib.patches
import matplotlib.ticker

BTCPP = "#f47230"   # categorical slot 2
KODAMA = "#257de0"  # categorical slot 1
INK = "#191919"
INK2 = "#666666"
GRID = "#e7e7e7"
AXIS = "#c2c2c2"


def fmt(ns: float) -> str:
    if ns >= 1000:
        return f"{ns / 1000:.1f} μs"
    return f"{ns:.0f} ns"


def main(src: str, dst: str) -> None:
    rows = [r for r in csv.DictReader(open(src)) if r["group"] == "robocon_latency"]
    order = ["p50", "p99", "p99.9"]
    data = {r["label"]: r for r in rows}
    nodes = rows[0]["n"]

    plt.rcParams.update({"font.family": "DejaVu Sans", "font.size": 11, "svg.fonttype": "none"})
    fig, ax = plt.subplots(figsize=(8, 3.8), dpi=100)
    fig.patch.set_facecolor("#ffffff")

    w = 0.36
    gap = 0.02  # surface gap between the two bars of a group
    xs = range(len(order))
    for x, label in zip(xs, order):
        a = float(data[label]["btcpp_ns"]) / 1000
        b = float(data[label]["kodama_ns"]) / 1000
        xa = x + w / 2 + gap / 2  # BT.CPP on the right
        xb = x - w / 2 - gap / 2  # kodama on the left
        ax.bar(xb, b, w, color=KODAMA, zorder=2)
        ax.bar(xa, a, w, color=BTCPP, zorder=2)
        ax.annotate(fmt(a * 1000), (xa, a), xytext=(0, 4), textcoords="offset points", ha="center", va="bottom", color=INK, fontsize=10)
        ax.annotate(fmt(b * 1000), (xb, b), xytext=(0, 4), textcoords="offset points", ha="center", va="bottom", color=INK, fontsize=10)
        ax.annotate(f"{a / b:.0f}× faster", (xb, b), xytext=(0, 20), textcoords="offset points", ha="center", va="bottom", color=INK2, fontsize=9)

    top = max(float(data[l]["btcpp_ns"]) for l in order) / 1000
    ax.set_ylim(0, top * 1.18)
    ax.set_xticks(list(xs))
    ax.set_xticklabels(order, color=INK)
    ax.tick_params(axis="x", length=0)
    ax.tick_params(axis="y", length=0, colors=INK2)
    ax.yaxis.set_major_formatter(matplotlib.ticker.FuncFormatter(lambda v, _: f"{v:g} μs"))
    ax.grid(axis="y", color=GRID, lw=1)
    ax.set_axisbelow(True)
    for side in ("top", "right", "left"):
        ax.spines[side].set_visible(False)
    ax.spines["bottom"].set_color(AXIS)
    ax.set_ylabel("tick latency (lower is better)", color=INK2, fontsize=10)

    fig.suptitle(f"Tick latency on a robocon-like tree ({nodes} nodes, 200k ticks)", x=0.02, ha="left", color=INK, fontsize=12, y=0.98)
    handles = [
        matplotlib.patches.Patch(color=KODAMA, label="kodama"),
        matplotlib.patches.Patch(color=BTCPP, label="BehaviorTree.CPP 4.11.1"),
    ]
    fig.legend(handles=handles, loc="upper left", bbox_to_anchor=(0.02, 0.9), ncol=2, frameon=False, labelcolor=INK2, fontsize=10, handletextpad=0.3, columnspacing=1.5)
    fig.subplots_adjust(left=0.11, right=0.98, top=0.76, bottom=0.09)
    fig.savefig(dst)
    print("wrote", dst)


if __name__ == "__main__":
    main(sys.argv[1], sys.argv[2])
