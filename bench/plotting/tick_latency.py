"""README 用: 典型的なツリーのパーセンタイルを1つの軸に並べる"""
import matplotlib.pyplot as plt
import matplotlib.ticker

from .style import BTCPP, INK, INK2, KODAMA, fmt, legend_handles, save, style_axes

PERCENTILES = ["p50", "p99", "p99.9"]


def tick_latency_chart(rows, dst: str) -> None:
    data = {r["label"]: r for r in rows if r["group"] == "tree_latency"}
    nodes = data["p50"]["n"]

    fig, ax = plt.subplots(figsize=(8, 3.8), dpi=100)
    fig.patch.set_facecolor("#ffffff")

    w = 0.36
    gap = 0.02
    xs = range(len(PERCENTILES))
    for x, label in zip(xs, PERCENTILES):
        a = float(data[label]["btcpp_ns"]) / 1000
        b = float(data[label]["kodama_ns"]) / 1000
        xb = x - w / 2 - gap / 2
        xa = x + w / 2 + gap / 2
        ax.bar(xb, b, w, color=KODAMA, zorder=2)
        ax.bar(xa, a, w, color=BTCPP, zorder=2)
        for xv, v in ((xa, a), (xb, b)):
            ax.annotate(fmt(v * 1000), (xv, v), xytext=(0, 4), textcoords="offset points", ha="center", va="bottom",
                        color=INK, fontsize=10)
        ax.annotate(f"{a / b:.0f}× faster", (xb, b), xytext=(0, 20), textcoords="offset points", ha="center",
                    va="bottom", color=INK2, fontsize=9)

    top = max(float(data[l]["btcpp_ns"]) for l in PERCENTILES) / 1000
    ax.set_ylim(0, top * 1.18)
    ax.set_xticks(list(xs))
    ax.set_xticklabels(PERCENTILES, color=INK)
    ax.tick_params(axis="x", length=0)
    ax.tick_params(axis="y", length=0, colors=INK2)
    ax.yaxis.set_major_formatter(matplotlib.ticker.FuncFormatter(lambda v, _: f"{v:g} μs"))
    style_axes(ax)
    ax.set_ylabel("tick latency (lower is better)", color=INK2, fontsize=10)

    fig.suptitle(f"Tick latency on a typical robot tree ({nodes} nodes, 200k ticks)", x=0.02, ha="left", color=INK,
                 fontsize=12, y=0.98)
    fig.legend(handles=legend_handles(), loc="upper left", bbox_to_anchor=(0.02, 0.9), ncol=2, frameon=False,
               labelcolor=INK2, fontsize=10, handletextpad=0.3, columnspacing=1.5)
    fig.subplots_adjust(left=0.11, right=0.98, top=0.76, bottom=0.09)
    save(fig, dst)
