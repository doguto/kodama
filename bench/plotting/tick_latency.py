"""README 用: 配達ロボットのツリーのパーセンタイルを1つの軸に並べる"""
import matplotlib.pyplot as plt
import matplotlib.ticker

from .style import BTCPP, INK, SECONDARY_INK, KODAMA, format_nanoseconds, legend_handles, save, style_axes

PERCENTILES = ["p50", "p99", "p99.9"]


def tick_latency_chart(rows, destination: str) -> None:
    data = {row["label"]: row for row in rows if row["group"] == "delivery"}
    nodes = data["p50"]["n"]

    figure, axes = plt.subplots(figsize=(8, 3.8), dpi=100)
    figure.patch.set_facecolor("#ffffff")

    width = 0.36
    gap = 0.02
    positions = range(len(PERCENTILES))

    for position, label in zip(positions, PERCENTILES):
        btcpp_time = float(data[label]["btcpp_ns"]) / 1000
        kodama_time = float(data[label]["kodama_ns"]) / 1000
        kodama_position = position - width / 2 - gap / 2
        btcpp_position = position + width / 2 + gap / 2

        axes.bar(kodama_position, kodama_time, width, color=KODAMA, zorder=2)
        axes.bar(btcpp_position, btcpp_time, width, color=BTCPP, zorder=2)

        for bar_position, value in ((btcpp_position, btcpp_time), (kodama_position, kodama_time)):
            axes.annotate(
                format_nanoseconds(value * 1000),
                (bar_position, value),
                xytext=(0, 4),
                textcoords="offset points",
                ha="center",
                va="bottom",
                color=INK,
                fontsize=10,
            )

        axes.annotate(
            f"{btcpp_time / kodama_time:.0f}× faster",
            (kodama_position, kodama_time),
            xytext=(0, 20),
            textcoords="offset points",
            ha="center",
            va="bottom",
            color=SECONDARY_INK,
            fontsize=9,
        )

    top = max(float(data[label]["btcpp_ns"]) for label in PERCENTILES) / 1000
    axes.set_ylim(0, top * 1.18)
    axes.set_xticks(list(positions))
    axes.set_xticklabels(PERCENTILES, color=INK)
    axes.tick_params(axis="x", length=0)
    axes.tick_params(axis="y", length=0, colors=SECONDARY_INK)
    axes.yaxis.set_major_formatter(matplotlib.ticker.FuncFormatter(lambda value, _: f"{value:g} μs"))
    style_axes(axes)
    axes.set_ylabel("tick latency (lower is better)", color=SECONDARY_INK, fontsize=10)

    figure.suptitle(
        f"Tick latency on a delivery robot tree ({nodes} nodes, 200k ticks)",
        x=0.02,
        ha="left",
        color=INK,
        fontsize=12,
        y=0.98,
    )
    figure.legend(
        handles=legend_handles(),
        loc="upper left",
        bbox_to_anchor=(0.02, 0.9),
        ncol=2,
        frameon=False,
        labelcolor=SECONDARY_INK,
        fontsize=10,
        handletextpad=0.3,
        columnspacing=1.5,
    )
    figure.subplots_adjust(left=0.11, right=0.98, top=0.76, bottom=0.09)

    save(figure, destination)
