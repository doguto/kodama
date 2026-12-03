"""ベンチマークのグループごとに1枚。ケースごとに縦軸を分けて並べる"""
import matplotlib.pyplot as plt
import matplotlib.ticker

from .style import BTCPP, INK, SECONDARY_INK, KODAMA, format_nanoseconds, legend_handles, save, style_axes


def speedup(ratio: float) -> str:
    return f"{ratio:.0f}× faster" if ratio >= 10 else f"{ratio:.1f}× faster"


def panels(title: str, subtitle: str, cases, destination: str) -> None:
    """cases: (panel_label, kodama_ns, btcpp_ns) のリスト"""
    panel_count = len(cases)
    figure, axes_grid = plt.subplots(1, panel_count, figsize=(2.3 * panel_count + 0.6, 3.6), dpi=100, squeeze=False)
    figure.patch.set_facecolor("#ffffff")
    for axes, (label, kodama_time, btcpp_time) in zip(axes_grid[0], cases):
        scale, unit = (1000.0, "μs") if max(kodama_time, btcpp_time) >= 1000 else (1.0, "ns")
        axes.bar(0, kodama_time / scale, 0.72, color=KODAMA, zorder=2)
        axes.bar(1, btcpp_time / scale, 0.72, color=BTCPP, zorder=2)
        axes.set_ylim(0, max(kodama_time, btcpp_time) / scale * 1.32)
        for position, value in ((0, kodama_time), (1, btcpp_time)):
            axes.annotate(format_nanoseconds(value), (position, value / scale), xytext=(0, 4), textcoords="offset points", ha="center", va="bottom",
                        color=INK, fontsize=9.5)
        axes.set_title(label, color=INK, fontsize=10.5, pad=20)
        axes.text(0.5, 1.02, speedup(btcpp_time / kodama_time), transform=axes.transAxes, ha="center", va="bottom", color=SECONDARY_INK, fontsize=9)
        axes.set_xticks([])
        axes.yaxis.set_major_locator(matplotlib.ticker.MaxNLocator(4))
        axes.yaxis.set_major_formatter(matplotlib.ticker.FuncFormatter(lambda value, _, unit=unit: f"{value:g} {unit}"))
        axes.tick_params(axis="y", length=0, colors=SECONDARY_INK, labelsize=9)
        style_axes(axes)
    figure.suptitle(title, x=0.01, ha="left", color=INK, fontsize=12.5, y=0.985)
    figure.text(0.01, 0.885, subtitle, ha="left", color=SECONDARY_INK, fontsize=10)
    figure.legend(handles=legend_handles(), loc="lower left", bbox_to_anchor=(0.01, 0.0), ncol=2, frameon=False,
               labelcolor=SECONDARY_INK, fontsize=10)
    figure.subplots_adjust(left=0.07 if panel_count > 2 else 0.12, right=0.99, top=0.68, bottom=0.12, wspace=0.55)
    save(figure, destination)


LEAF_NAMES = {
    "Noop": "Noop",
    "ReadInteger {k}": "input port\n(blackboard)",
    "ReadInteger literal": "input port\n(literal)",
    "Timeout(Noop)": "Timeout\naround Noop",
}


def group_charts(rows, output_directory: str) -> None:
    def cases(group, name, label=None):
        return [(name(row), float(row["kodama_ns"]), float(row["btcpp_ns"])) for row in rows
                if row["group"] == group and (label is None or row["label"] == label)]

    per_size = lambda row: f"N = {row['n']}"
    per_depth = lambda row: f"depth {row['n']}"

    panels("Sequence with N leaves (every leaf completes every tick)", "1 tick, per N",
           cases("width", per_size), f"{output_directory}/width.svg")
    panels("Nested Sequences of depth D, leaf completes every tick", "1 tick, per depth",
           cases("depth", per_depth), f"{output_directory}/depth.svg")
    panels("Nested Sequences of depth D, leaf keeps Running", "1 tick in steady state, per depth",
           cases("depth_running", per_depth), f"{output_directory}/depth_running.svg")
    panels("Sequence: N conditions, then a Running action", "1 tick in steady state, per N",
           cases("running_conds", per_size, "Sequence"), f"{output_directory}/conds_sequence.svg")
    panels("ReactiveSequence: N pure conditions, then a Running action", "inputs unchanged; 1 tick, per N",
           cases("running_conds", per_size, "ReactiveSequence(pure_memo)"), f"{output_directory}/conds_reactive_pure.svg")
    panels("ReactiveSequence: N impure conditions, then a Running action", "re-evaluated every tick; 1 tick, per N",
           cases("running_conds", per_size, "ReactiveSequence(impure)"), f"{output_directory}/conds_reactive_impure.svg")
    panels("Single nodes", "1 tick of a one-node tree",
           cases("leaf", lambda row: LEAF_NAMES.get(row["label"], row["label"])), f"{output_directory}/single_nodes.svg")

    latency_cases = [case for case in cases("tree_latency", lambda row: row["label"]) if case[0] in ("p50", "p99", "p99.9")]
    nodes = next(row["n"] for row in rows if row["group"] == "tree_latency")
    panels(f"Typical robot tree ({nodes} nodes, 200k ticks)", "tick latency percentiles", latency_cases,
           f"{output_directory}/tree_latency.svg")
