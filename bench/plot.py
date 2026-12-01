#!/usr/bin/env python3
"""Render the README chart from bench_compare output.

usage: python3 bench/plot.py bench/results/latest.csv bench/results/robocon_latency.svg
"""
import csv
import sys

import matplotlib

matplotlib.use("Agg")
import matplotlib.pyplot as plt
from matplotlib.ticker import FixedLocator, NullLocator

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
    fig, ax = plt.subplots(figsize=(8, 3.2), dpi=100)
    fig.patch.set_facecolor("#ffffff")

    ys = list(range(len(order)))[::-1]
    for y, label in zip(ys, order):
        a = float(data[label]["btcpp_ns"])
        b = float(data[label]["kodama_ns"])
        ax.plot([b, a], [y, y], color=AXIS, lw=2, zorder=1, solid_capstyle="round")
        ax.scatter([a], [y], s=110, color=BTCPP, zorder=3, edgecolors="#ffffff", linewidths=2)
        ax.scatter([b], [y], s=110, color=KODAMA, zorder=3, edgecolors="#ffffff", linewidths=2)
        ax.annotate(fmt(a), (a, y), xytext=(0, 11), textcoords="offset points", ha="center", va="bottom", color=INK, fontsize=10)
        ax.annotate(fmt(b), (b, y), xytext=(0, 11), textcoords="offset points", ha="center", va="bottom", color=INK, fontsize=10)
        ax.annotate(f"{a / b:.0f}× faster", (a, y), xytext=(14, 0), textcoords="offset points", ha="left", va="center", color=INK2, fontsize=10)

    ax.set_xscale("log")
    ax.set_xlim(20, 400000)
    ticks = [10**k for k in range(2, 6)]
    ax.xaxis.set_major_locator(FixedLocator(ticks))
    ax.xaxis.set_minor_locator(NullLocator())
    ax.set_xticklabels(["100 ns", "1 μs", "10 μs", "100 μs"], color=INK2)
    ax.set_yticks(ys)
    ax.set_yticklabels(order, color=INK)
    ax.set_ylim(-0.6, len(order) - 0.3)
    ax.tick_params(length=0)
    ax.grid(axis="x", color=GRID, lw=1)
    ax.set_axisbelow(True)
    for side in ("top", "right", "left"):
        ax.spines[side].set_visible(False)
    ax.spines["bottom"].set_color(AXIS)
    ax.set_xlabel("tick latency (log scale, lower is better)", color=INK2, fontsize=10)

    fig.suptitle(f"Tick latency on a robocon-like tree ({nodes} nodes, 200k ticks)", x=0.02, ha="left", color=INK, fontsize=12, y=0.98)
    handles = [
        plt.Line2D([], [], marker="o", ls="", color=KODAMA, markersize=9, label="kodama"),
        plt.Line2D([], [], marker="o", ls="", color=BTCPP, markersize=9, label="BehaviorTree.CPP 4.11.1"),
    ]
    fig.legend(handles=handles, loc="upper left", bbox_to_anchor=(0.02, 0.9), ncol=2, frameon=False, labelcolor=INK2, fontsize=10, handletextpad=0.3, columnspacing=1.5)
    fig.subplots_adjust(left=0.08, right=0.97, top=0.72, bottom=0.17)
    fig.savefig(dst)
    print("wrote", dst)


if __name__ == "__main__":
    main(sys.argv[1], sys.argv[2])
