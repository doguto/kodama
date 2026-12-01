#!/usr/bin/env python3
"""Render one chart per benchmark group from bench_compare output.

Each case gets its own panel with its own y axis, so small and large cases
stay readable side by side.

usage: python3 bench/plot_all.py bench/results/latest.csv bench/results/charts
"""
import csv
import os
import sys

import matplotlib

matplotlib.use("Agg")
import matplotlib.patches
import matplotlib.pyplot as plt
import matplotlib.ticker

KODAMA = "#257de0"
BTCPP = "#f47230"
INK = "#191919"
INK2 = "#666666"
GRID = "#e7e7e7"
AXIS = "#c2c2c2"


def fmt(ns: float) -> str:
    if ns >= 1_000_000:
        return f"{ns / 1_000_000:.1f} ms"
    if ns >= 1000:
        return f"{ns / 1000:.1f} μs"
    return f"{ns:.0f} ns" if ns >= 10 else f"{ns:.1f} ns"


def unit_for(max_ns: float):
    if max_ns >= 1000:
        return 1000.0, "μs"
    return 1.0, "ns"


def panels(title: str, subtitle: str, cases, dst: str) -> None:
    """cases: list of (panel_label, kodama_ns, btcpp_ns)"""
    plt.rcParams.update({"font.family": "DejaVu Sans", "font.size": 11, "svg.fonttype": "none"})
    n = len(cases)
    fig, axes = plt.subplots(1, n, figsize=(2.3 * n + 0.6, 3.6), dpi=100, squeeze=False)
    fig.patch.set_facecolor("#ffffff")
    for ax, (label, k, b) in zip(axes[0], cases):
        scale, unit = unit_for(max(k, b))
        xs = [0, 1]
        ax.bar(xs[0], k / scale, 0.72, color=KODAMA, zorder=2)
        ax.bar(xs[1], b / scale, 0.72, color=BTCPP, zorder=2)
        top = max(k, b) / scale
        ax.set_ylim(0, top * 1.32)
        for x, v in ((xs[0], k), (xs[1], b)):
            ax.annotate(fmt(v), (x, v / scale), xytext=(0, 4), textcoords="offset points", ha="center", va="bottom",
                        color=INK, fontsize=9.5)
        ax.set_title(label, color=INK, fontsize=10.5, pad=20)
        ax.text(0.5, 1.02, f"{b / k:.0f}× faster" if b / k >= 10 else f"{b / k:.1f}× faster", transform=ax.transAxes,
                ha="center", va="bottom", color=INK2, fontsize=9)
        ax.set_xticks([])
        ax.yaxis.set_major_locator(matplotlib.ticker.MaxNLocator(4))
        ax.yaxis.set_major_formatter(matplotlib.ticker.FuncFormatter(lambda v, _, u=unit: f"{v:g} {u}"))
        ax.tick_params(axis="y", length=0, colors=INK2, labelsize=9)
        ax.grid(axis="y", color=GRID, lw=1)
        ax.set_axisbelow(True)
        for side in ("top", "right", "left"):
            ax.spines[side].set_visible(False)
        ax.spines["bottom"].set_color(AXIS)
    fig.suptitle(title, x=0.01, ha="left", color=INK, fontsize=12.5, y=0.985)
    fig.text(0.01, 0.885, subtitle, ha="left", color=INK2, fontsize=10)
    handles = [
        matplotlib.patches.Patch(color=KODAMA, label="kodama"),
        matplotlib.patches.Patch(color=BTCPP, label="BehaviorTree.CPP 4.11.1"),
    ]
    fig.legend(handles=handles, loc="lower left", bbox_to_anchor=(0.01, 0.0), ncol=2, frameon=False, labelcolor=INK2,
               fontsize=10)
    fig.subplots_adjust(left=0.07 if n > 2 else 0.12, right=0.99, top=0.68, bottom=0.12, wspace=0.55)
    fig.savefig(dst)
    plt.close(fig)
    print("wrote", dst)


def main(src: str, outdir: str) -> None:
    os.makedirs(outdir, exist_ok=True)
    rows = list(csv.DictReader(open(src)))

    def pick(group, label=None):
        return [r for r in rows if r["group"] == group and (label is None or r["label"] == label)]

    def cases(rs, name):
        return [(name(r), float(r["kodama_ns"]), float(r["btcpp_ns"])) for r in rs]

    panels("Sequence with N leaves (every leaf completes every tick)", "1 tick, per N",
           cases(pick("width"), lambda r: f"N = {r['n']}"), f"{outdir}/width.svg")
    panels("Nested Sequences of depth D, leaf completes every tick", "1 tick, per depth",
           cases(pick("depth"), lambda r: f"depth {r['n']}"), f"{outdir}/depth.svg")
    panels("Nested Sequences of depth D, leaf keeps Running", "1 tick in steady state, per depth",
           cases(pick("depth_running"), lambda r: f"depth {r['n']}"), f"{outdir}/depth_running.svg")
    panels("Sequence: N conditions, then a Running action", "1 tick in steady state, per N",
           cases(pick("running_conds", "Sequence"), lambda r: f"N = {r['n']}"), f"{outdir}/conds_sequence.svg")
    panels("ReactiveSequence: N pure conditions, then a Running action", "inputs unchanged; 1 tick, per N",
           cases(pick("running_conds", "ReactiveSequence(pure_memo)"), lambda r: f"N = {r['n']}"),
           f"{outdir}/conds_reactive_pure.svg")
    panels("ReactiveSequence: N impure conditions, then a Running action", "re-evaluated every tick; 1 tick, per N",
           cases(pick("running_conds", "ReactiveSequence(impure)"), lambda r: f"N = {r['n']}"),
           f"{outdir}/conds_reactive_impure.svg")
    leaf_names = {"Noop": "Noop", "ReadInt {k}": "input port\n(blackboard)", "ReadInt literal": "input port\n(literal)",
                  "Timeout(Noop)": "Timeout\naround Noop"}
    panels("Single nodes", "1 tick of a one-node tree",
           cases(pick("leaf"), lambda r: leaf_names.get(r["label"], r["label"])), f"{outdir}/single_nodes.svg")
    tl = [r for r in pick("tree_latency") if r["label"] in ("p50", "p99", "p99.9")]
    panels("Typical robot tree (67 nodes, 200k ticks)", "tick latency percentiles",
           cases(tl, lambda r: r["label"]), f"{outdir}/tree_latency.svg")


if __name__ == "__main__":
    main(sys.argv[1], sys.argv[2])
