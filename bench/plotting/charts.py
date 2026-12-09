"""bench_compare・py_trees_benchmark.py の結果から、ケースごとに1枚描く. N を変えるケースは線グラフ、ほかは横棒"""
import matplotlib.pyplot as plt
import matplotlib.ticker
from matplotlib.lines import Line2D

from .style import BTCPP, BTCPP_NAME, INK, KODAMA, SECONDARY_INK, format_nanoseconds, save, style_axes

# 色は表示順に固定する. 名前を線の端と棒の横に添えるので、色だけで見分けさせない
ENGINES = {
    "kodama": ("kodama", KODAMA, "o"),
    "btcpp": (BTCPP_NAME, BTCPP, "s"),
    "bt_cc": ("bt.cc", "#00b894", "D"),
    "brain_tree": ("BrainTree", "#f2a600", "^"),
    "beehive": ("beehive", "#ee7fac", "v"),
    "py_trees": ("py_trees 2.6.0", "#008a17", "P"),
}

# N に対する伸び方を見せるケース: (group, label) -> (タイトル, サブタイトル)
SCALING_TITLES = {
    ("traverse", "Wide"): (
        "Sequence with N Noop leaves",
        "1 tick, per N. Not equal work: kodama ticks one Noop per tick, the others tick all N",
    ),
    ("traverse", "Deep"): ("Nested Sequences of depth N, Noop leaf", "1 tick, per depth"),
    ("resume", "Deep"): ("Nested Sequences of depth N, leaf keeps Running", "1 tick in steady state, per depth"),
    ("guard", "Sequence"): (
        "Sequence (If in kodama): N conditions, then a Running action",
        "conditions checked on entry only; 1 tick in steady state, per N",
    ),
    ("guard", "Reactive"): (
        "Reactive sequence (While in kodama): N conditions, then a Running action",
        "conditions checked every tick; 1 tick, per N",
    ),
}

# サイズのないケース: group -> (タイトル, サブタイトル, ラベル)
UNSIZED_TITLES = {
    "traverse": ("Single leaf", "1 tick of a one-node tree", ["Leaf"]),
    "port": ("Blackboard read / write", "1 tick of a one-node tree", ["ReadBlackboard", "Write"]),
    "lifecycle": (
        "Action lifecycle",
        "StartAndSucceed: enter and finish every tick / Halt: interrupted every other tick",
        ["StartAndSucceed", "Halt"],
    ),
    "decorator": ("Timeout around Noop", "1 tick", ["TimeoutNoop"]),
}

SCENARIO_TITLES = {
    "delivery": "Delivery robot tree, same shape as example/ (200k ticks)",
    "robot": "Reactive tree with 30 conditions, stress test (200k ticks)",
}


def header(figure, title: str, subtitle: str) -> None:
    figure.patch.set_facecolor("#ffffff")
    figure.suptitle(title, x=0.01, ha="left", color=INK, fontsize=12.5, y=0.985)
    figure.text(0.01, 0.91, subtitle, ha="left", color=SECONDARY_INK, fontsize=10)


def scaling(title: str, subtitle: str, series, destination: str) -> None:
    """series: engine -> [(N, ns)]. 両対数にして、傾きで計算量を、線の間隔で速度比を読めるようにする"""
    figure, axes = plt.subplots(figsize=(8.4, 4.8), dpi=100)
    header(figure, title, subtitle)

    ends = []
    for engine, points in series.items():
        name, color, marker = ENGINES[engine]
        sizes = [size for size, _ in points]
        times = [time for _, time in points]
        axes.plot(sizes, times, color=color, lw=2, marker=marker, markersize=6, zorder=3)
        ends.append((times[-1], sizes[-1], f"{name}  {format_nanoseconds(times[-1])}"))

    # 線の右端に名前を置く. 近い名前が重ならないよう、対数で一定の間隔をあける
    ends.sort()
    minimum_ratio = 1.8
    positions = []
    for time, _, _ in ends:
        positions.append(max(time, positions[-1] * minimum_ratio) if positions else time)
    for (time, size, label), position in zip(ends, positions):
        axes.annotate(
            label,
            (size, time),
            xytext=(size * 1.25, position),
            textcoords="data",
            va="center",
            color=INK,
            fontsize=9,
        )

    sizes = sorted({size for points in series.values() for size, _ in points})
    all_times = [time for points in series.values() for _, time in points]
    axes.set_xscale("log")
    axes.set_yscale("log")
    axes.set_xticks(sizes)
    axes.xaxis.set_major_formatter(matplotlib.ticker.FuncFormatter(lambda value, _: f"{value:g}"))
    axes.xaxis.set_minor_locator(matplotlib.ticker.NullLocator())
    # 端の名前を置く余白. 横軸の範囲が広いほど同じ倍率では狭くなるので、範囲に合わせて広げる
    axes.set_xlim(sizes[0] / 1.5, sizes[-1] * max(12, (sizes[-1] / sizes[0]) ** 0.45))
    axes.set_ylim(min(all_times) / 2, max(positions[-1], max(all_times)) * 2)
    axes.yaxis.set_major_formatter(matplotlib.ticker.FuncFormatter(lambda value, _: format_nanoseconds(value)))
    axes.yaxis.set_minor_locator(matplotlib.ticker.NullLocator())
    axes.set_xlabel("N", color=SECONDARY_INK, fontsize=10)
    axes.tick_params(colors=SECONDARY_INK, labelsize=9, length=0)
    style_axes(axes)

    figure.legend(
        handles=[
            Line2D([], [], color=ENGINES[engine][1], marker=ENGINES[engine][2], lw=2, label=ENGINES[engine][0])
            for engine in series
        ],
        loc="upper left",
        bbox_to_anchor=(0.01, 0.89),
        ncol=len(series),
        frameon=False,
        labelcolor=SECONDARY_INK,
        fontsize=9,
        handlelength=1.6,
        columnspacing=1.2,
    )
    figure.subplots_adjust(left=0.1, right=0.98, top=0.78, bottom=0.12)
    save(figure, destination)


def bars(title: str, subtitle: str, panels, destination: str, engines=tuple(ENGINES)) -> None:
    """panels: [(パネル名, {engine: ns})]. 桁が大きく違うので横軸は対数にし、値を棒の横に書く"""
    figure, axes_row = plt.subplots(
        1, len(panels), figsize=(4.2 * len(panels) + 1.4, 0.42 * len(engines) + 1.9), dpi=100, squeeze=False
    )
    header(figure, title, subtitle)
    all_times = [time for _, times in panels for time in times.values()]

    for index, (axes, (label, times)) in enumerate(zip(axes_row[0], panels)):
        for position, engine in enumerate(engines):
            if engine not in times:
                axes.text(min(all_times) / 1.8, position, "not available", va="center", color=SECONDARY_INK, fontsize=9)
                continue
            axes.barh(position, times[engine], 0.68, color=ENGINES[engine][1], zorder=2)
            axes.annotate(
                format_nanoseconds(times[engine]),
                (times[engine], position),
                xytext=(4, 0),
                textcoords="offset points",
                va="center",
                color=INK,
                fontsize=9,
            )
        axes.set_xscale("log")
        axes.set_xlim(min(all_times) / 2, max(all_times) * 6)
        axes.xaxis.set_major_formatter(matplotlib.ticker.FuncFormatter(lambda value, _: format_nanoseconds(value)))
        axes.xaxis.set_minor_locator(matplotlib.ticker.NullLocator())
        axes.set_yticks(range(len(engines)))
        axes.set_yticklabels([ENGINES[engine][0] for engine in engines] if index == 0 else [])
        axes.invert_yaxis()
        axes.set_title(label, color=INK, fontsize=10.5, loc="left")
        axes.tick_params(colors=SECONDARY_INK, labelsize=9, length=0)
        axes.grid(axis="x", color="#e7e7e7", lw=1)
        axes.set_axisbelow(True)
        for side in ("top", "right", "bottom"):
            axes.spines[side].set_visible(False)
        axes.spines["left"].set_color("#c2c2c2")

    figure.subplots_adjust(left=0.17 if len(panels) > 1 else 0.3, right=0.97, top=0.72, bottom=0.08, wspace=0.08)
    save(figure, destination)


def snake_case(name: str) -> str:
    return "".join(f"_{character.lower()}" if character.isupper() else character for character in name).lstrip("_")


def charts(rows, output_directory: str) -> None:
    def times(group: str, label: str):
        return {row["engine"]: float(row["ns"]) for row in rows if row["group"] == group and row["label"] == label}

    for (group, label), (title, subtitle) in SCALING_TITLES.items():
        series = {}
        for engine in ENGINES:
            points = sorted(
                (int(row["n"]), float(row["ns"]))
                for row in rows
                if row["group"] == group and row["label"] == label and row["engine"] == engine
            )
            if points:
                series[engine] = points
        scaling(title, subtitle, series, f"{output_directory}/{group}_{snake_case(label)}.svg")

    for group, (title, subtitle, labels) in UNSIZED_TITLES.items():
        bars(title, subtitle, [(label, times(group, label)) for label in labels], f"{output_directory}/{group}.svg")

    for group, title in SCENARIO_TITLES.items():
        bars(
            title,
            "tick latency percentiles",
            [(percentile, times(group, percentile)) for percentile in ("p50", "p99.9")],
            f"{output_directory}/{group}.svg",
        )
