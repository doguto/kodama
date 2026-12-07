"""ベンチマークのグループごとに1枚。木の幅・深さを変えるケースは N を横軸にした線グラフ、ほかは縦軸を分けた棒グラフ"""
import re

import matplotlib.pyplot as plt
import matplotlib.ticker

from .style import BTCPP, INK, SECONDARY_INK, KODAMA, format_nanoseconds, legend_handles, save, style_axes


def speedup(ratio: float) -> str:
    return f"{ratio:.0f}× faster" if ratio >= 10 else f"{ratio:.1f}× faster"


def panels(title: str, subtitle: str, cases, destination: str) -> None:
    """cases: (panel_label, kodama_ns, btcpp_ns) のリスト"""
    panel_count = len(cases)
    figure, axes_grid = plt.subplots(
        1, panel_count, figsize=(2.3 * panel_count + 0.6, 3.6), dpi=100, squeeze=False
    )
    figure.patch.set_facecolor("#ffffff")

    for axes, (label, kodama_time, btcpp_time) in zip(axes_grid[0], cases):
        scale, unit = (1000.0, "μs") if max(kodama_time, btcpp_time) >= 1000 else (1.0, "ns")

        axes.bar(0, kodama_time / scale, 0.72, color=KODAMA, zorder=2)
        axes.bar(1, btcpp_time / scale, 0.72, color=BTCPP, zorder=2)
        axes.set_ylim(0, max(kodama_time, btcpp_time) / scale * 1.32)

        for position, value in ((0, kodama_time), (1, btcpp_time)):
            axes.annotate(
                format_nanoseconds(value),
                (position, value / scale),
                xytext=(0, 4),
                textcoords="offset points",
                ha="center",
                va="bottom",
                color=INK,
                fontsize=9.5,
            )

        axes.set_title(label, color=INK, fontsize=10.5, pad=20)
        axes.text(
            0.5,
            1.02,
            speedup(btcpp_time / kodama_time),
            transform=axes.transAxes,
            ha="center",
            va="bottom",
            color=SECONDARY_INK,
            fontsize=9,
        )

        axes.set_xticks([])
        axes.yaxis.set_major_locator(matplotlib.ticker.MaxNLocator(4))
        axes.yaxis.set_major_formatter(
            matplotlib.ticker.FuncFormatter(lambda value, _, unit=unit: f"{value:g} {unit}")
        )
        axes.tick_params(axis="y", length=0, colors=SECONDARY_INK, labelsize=9)
        style_axes(axes)

    figure.suptitle(title, x=0.01, ha="left", color=INK, fontsize=12.5, y=0.985)
    figure.text(0.01, 0.885, subtitle, ha="left", color=SECONDARY_INK, fontsize=10)
    figure.legend(
        handles=legend_handles(),
        loc="lower left",
        bbox_to_anchor=(0.01, 0.0),
        ncol=2,
        frameon=False,
        labelcolor=SECONDARY_INK,
        fontsize=10,
    )
    figure.subplots_adjust(
        left=0.07 if panel_count > 2 else 0.12, right=0.99, top=0.68, bottom=0.12, wspace=0.55
    )

    save(figure, destination)


def scaling(title: str, subtitle: str, sizes, kodama_times, btcpp_times, destination: str) -> None:
    """両対数にして、傾きで計算量を、線の間隔で速度比を読めるようにする"""
    figure, axes = plt.subplots(figsize=(7.2, 4.2), dpi=100)
    figure.patch.set_facecolor("#ffffff")

    for times, color, label_offset in ((btcpp_times, BTCPP, 7), (kodama_times, KODAMA, -14)):
        axes.plot(sizes, times, color=color, lw=2, marker="o", markersize=5, zorder=3)
        for size, value in zip(sizes, times):
            axes.annotate(
                format_nanoseconds(value),
                (size, value),
                xytext=(0, label_offset),
                textcoords="offset points",
                ha="center",
                color=INK,
                fontsize=9,
            )

    axes.annotate(
        speedup(btcpp_times[-1] / kodama_times[-1]),
        (sizes[-1], (btcpp_times[-1] * kodama_times[-1]) ** 0.5),
        xytext=(10, 0),
        textcoords="offset points",
        va="center",
        color=SECONDARY_INK,
        fontsize=9,
    )

    axes.set_xscale("log")
    axes.set_yscale("log")
    axes.set_xticks(sizes)
    axes.xaxis.set_major_formatter(matplotlib.ticker.FuncFormatter(lambda value, _: f"{value:g}"))
    axes.xaxis.set_minor_locator(matplotlib.ticker.NullLocator())
    axes.set_xlim(sizes[0] / 1.6, sizes[-1] * 5)
    axes.set_ylim(min(kodama_times) / 3, max(btcpp_times) * 3)
    axes.yaxis.set_major_formatter(matplotlib.ticker.FuncFormatter(lambda value, _: format_nanoseconds(value)))
    axes.yaxis.set_minor_locator(matplotlib.ticker.NullLocator())
    axes.set_xlabel("N", color=SECONDARY_INK, fontsize=10)
    axes.tick_params(colors=SECONDARY_INK, labelsize=9, length=0)
    style_axes(axes)

    figure.suptitle(title, x=0.01, ha="left", color=INK, fontsize=12.5, y=0.985)
    figure.text(0.01, 0.895, subtitle, ha="left", color=SECONDARY_INK, fontsize=10)
    figure.legend(
        handles=legend_handles(),
        loc="upper left",
        bbox_to_anchor=(0.01, 0.87),
        ncol=2,
        frameon=False,
        labelcolor=SECONDARY_INK,
        fontsize=10,
    )
    figure.subplots_adjust(left=0.12, right=0.97, top=0.76, bottom=0.13)

    save(figure, destination)


# N に対する伸び方を見せるケース: (group, label) -> (タイトル, サブタイトル)。charts/<group>_<label>.svg に線グラフを描く
SCALING_TITLES = {
    ("traverse", "Wide"): ("Sequence with N Noop leaves", "1 tick, per N. Not equal work: kodama ticks one Noop per tick, BT.CPP ticks all N"),
    ("traverse", "Deep"): ("Nested Sequences of depth N, Noop leaf", "1 tick, per depth"),
    ("resume", "Deep"): ("Nested Sequences of depth N, leaf keeps Running", "1 tick in steady state, per depth"),
}

# ほかのサイズのあるケース: (group, label) -> (タイトル, サブタイトル)。charts/<group>_<label>.svg にサイズごとのパネルを並べる
SIZED_TITLES = {
    ("guard", "Sequence"): ("Sequence (BT.CPP) / If (kodama): N conditions, then a Running action", "1 tick in steady state, per N"),
    ("guard", "ReactivePure"): (
        "ReactiveSequence (BT.CPP) / While (kodama): N conditions, then a Running action",
        "inputs unchanged; 1 tick, per N",
    ),
    ("guard", "ReactiveImpure"): (
        "ReactiveSequence (BT.CPP) / While (kodama): N conditions, then a Running action",
        "re-evaluated every tick; 1 tick, per N",
    ),
}

# サイズのないケース: group -> (タイトル, サブタイトル)。charts/<group>.svg にケースごとのパネルを並べる
UNSIZED_TITLES = {
    "traverse": ("Single leaf", "1 tick of a one-node tree"),
    "port": ("Ports", "1 tick of a one-node tree"),
    "lifecycle": (
        "Action lifecycle",
        "StartAndSucceed: enter and finish every tick / Halt: interrupted every other tick",
    ),
    "decorator": ("Decorators", "1 tick, around Noop"),
}


def snake_case(name: str) -> str:
    return re.sub(r"(?<!^)(?=[A-Z])", "_", name).lower()


def group_charts(rows, output_directory: str) -> None:
    operations = [row for row in rows if row["group"] not in ("delivery", "robot")]
    timing = lambda row: (float(row["kodama_ns"]), float(row["btcpp_ns"]))

    for (group, label), (title, subtitle) in SCALING_TITLES.items():
        cases = [row for row in operations if row["group"] == group and row["label"] == label]
        scaling(
            title,
            subtitle,
            [int(row["n"]) for row in cases],
            [float(row["kodama_ns"]) for row in cases],
            [float(row["btcpp_ns"]) for row in cases],
            f"{output_directory}/{group}_{snake_case(label)}.svg",
        )

    for (group, label), (title, subtitle) in SIZED_TITLES.items():
        cases = [
            (f"N = {row['n']}", *timing(row))
            for row in operations
            if row["group"] == group and row["label"] == label
        ]
        panels(title, subtitle, cases, f"{output_directory}/{group}_{snake_case(label)}.svg")

    for group, (title, subtitle) in UNSIZED_TITLES.items():
        cases = [(row["label"], *timing(row)) for row in operations if row["group"] == group and row["n"] == "0"]
        panels(title, subtitle, cases, f"{output_directory}/{group}.svg")

    for group, title in (
        ("delivery", "Delivery robot tree, same shape as example/ ({nodes} nodes, 200k ticks)"),
        ("robot", "Reactive tree with 30 conditions, stress test ({nodes} nodes, 200k ticks)"),
    ):
        latency_cases = [
            (row["label"], *timing(row))
            for row in rows
            if row["group"] == group and row["label"] in ("p50", "p99", "p99.9")
        ]
        nodes = next(row["n"] for row in rows if row["group"] == group)
        panels(title.format(nodes=nodes), "tick latency percentiles", latency_cases, f"{output_directory}/{group}.svg")
