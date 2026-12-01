"""ベンチマークのグループごとに1枚。ケースごとに縦軸を分けて並べる"""
import matplotlib.pyplot as plt
import matplotlib.ticker

from .style import BTCPP, INK, INK2, KODAMA, fmt, legend_handles, save, style_axes


def speedup(ratio: float) -> str:
    return f"{ratio:.0f}× faster" if ratio >= 10 else f"{ratio:.1f}× faster"


def panels(title: str, subtitle: str, cases, dst: str) -> None:
    """cases: (panel_label, kodama_ns, btcpp_ns) のリスト"""
    n = len(cases)
    fig, axes = plt.subplots(1, n, figsize=(2.3 * n + 0.6, 3.6), dpi=100, squeeze=False)
    fig.patch.set_facecolor("#ffffff")
    for ax, (label, k, b) in zip(axes[0], cases):
        scale, unit = (1000.0, "μs") if max(k, b) >= 1000 else (1.0, "ns")
        ax.bar(0, k / scale, 0.72, color=KODAMA, zorder=2)
        ax.bar(1, b / scale, 0.72, color=BTCPP, zorder=2)
        ax.set_ylim(0, max(k, b) / scale * 1.32)
        for x, v in ((0, k), (1, b)):
            ax.annotate(fmt(v), (x, v / scale), xytext=(0, 4), textcoords="offset points", ha="center", va="bottom",
                        color=INK, fontsize=9.5)
        ax.set_title(label, color=INK, fontsize=10.5, pad=20)
        ax.text(0.5, 1.02, speedup(b / k), transform=ax.transAxes, ha="center", va="bottom", color=INK2, fontsize=9)
        ax.set_xticks([])
        ax.yaxis.set_major_locator(matplotlib.ticker.MaxNLocator(4))
        ax.yaxis.set_major_formatter(matplotlib.ticker.FuncFormatter(lambda v, _, u=unit: f"{v:g} {u}"))
        ax.tick_params(axis="y", length=0, colors=INK2, labelsize=9)
        style_axes(ax)
    fig.suptitle(title, x=0.01, ha="left", color=INK, fontsize=12.5, y=0.985)
    fig.text(0.01, 0.885, subtitle, ha="left", color=INK2, fontsize=10)
    fig.legend(handles=legend_handles(), loc="lower left", bbox_to_anchor=(0.01, 0.0), ncol=2, frameon=False,
               labelcolor=INK2, fontsize=10)
    fig.subplots_adjust(left=0.07 if n > 2 else 0.12, right=0.99, top=0.68, bottom=0.12, wspace=0.55)
    save(fig, dst)


LEAF_NAMES = {
    "Noop": "Noop",
    "ReadInt {k}": "input port\n(blackboard)",
    "ReadInt literal": "input port\n(literal)",
    "Timeout(Noop)": "Timeout\naround Noop",
}


def group_charts(rows, outdir: str) -> None:
    def cases(group, name, label=None):
        return [(name(r), float(r["kodama_ns"]), float(r["btcpp_ns"])) for r in rows
                if r["group"] == group and (label is None or r["label"] == label)]

    per_n = lambda r: f"N = {r['n']}"
    per_depth = lambda r: f"depth {r['n']}"

    panels("Sequence with N leaves (every leaf completes every tick)", "1 tick, per N",
           cases("width", per_n), f"{outdir}/width.svg")
    panels("Nested Sequences of depth D, leaf completes every tick", "1 tick, per depth",
           cases("depth", per_depth), f"{outdir}/depth.svg")
    panels("Nested Sequences of depth D, leaf keeps Running", "1 tick in steady state, per depth",
           cases("depth_running", per_depth), f"{outdir}/depth_running.svg")
    panels("Sequence: N conditions, then a Running action", "1 tick in steady state, per N",
           cases("running_conds", per_n, "Sequence"), f"{outdir}/conds_sequence.svg")
    panels("ReactiveSequence: N pure conditions, then a Running action", "inputs unchanged; 1 tick, per N",
           cases("running_conds", per_n, "ReactiveSequence(pure_memo)"), f"{outdir}/conds_reactive_pure.svg")
    panels("ReactiveSequence: N impure conditions, then a Running action", "re-evaluated every tick; 1 tick, per N",
           cases("running_conds", per_n, "ReactiveSequence(impure)"), f"{outdir}/conds_reactive_impure.svg")
    panels("Single nodes", "1 tick of a one-node tree",
           cases("leaf", lambda r: LEAF_NAMES.get(r["label"], r["label"])), f"{outdir}/single_nodes.svg")

    tl = [c for c in cases("tree_latency", lambda r: r["label"]) if c[0] in ("p50", "p99", "p99.9")]
    nodes = next(r["n"] for r in rows if r["group"] == "tree_latency")
    panels(f"Typical robot tree ({nodes} nodes, 200k ticks)", "tick latency percentiles", tl,
           f"{outdir}/tree_latency.svg")
