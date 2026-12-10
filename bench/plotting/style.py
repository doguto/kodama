import matplotlib

matplotlib.use("Agg")
import matplotlib.patches
import matplotlib.pyplot as plt

KODAMA = "#257de0"
# 最適化を切った kodama. 同じ色相を薄くし、線の端の名前で見分ける
KODAMA_UNOPTIMIZED = "#92bdf0"
BTCPP = "#f47230"
INK = "#191919"
SECONDARY_INK = "#666666"
GRID = "#e7e7e7"
AXIS = "#c2c2c2"
BTCPP_NAME = "BehaviorTree.CPP 4.11.1"

plt.rcParams.update({"font.family": "DejaVu Sans", "font.size": 11, "svg.fonttype": "none"})


def format_nanoseconds(nanoseconds: float) -> str:
    if nanoseconds >= 1_000_000:
        return f"{nanoseconds / 1_000_000:.1f} ms"
    if nanoseconds >= 1000:
        return f"{nanoseconds / 1000:.1f} μs"
    return f"{nanoseconds:.0f} ns" if nanoseconds >= 10 else f"{nanoseconds:.1f} ns"


def legend_handles():
    return [
        matplotlib.patches.Patch(color=KODAMA, label="kodama"),
        matplotlib.patches.Patch(color=BTCPP, label=BTCPP_NAME),
    ]


def style_axes(axes) -> None:
    axes.grid(axis="y", color=GRID, lw=1)
    axes.set_axisbelow(True)
    for side in ("top", "right", "left"):
        axes.spines[side].set_visible(False)
    axes.spines["bottom"].set_color(AXIS)


def save(figure, destination: str) -> None:
    figure.savefig(destination)
    plt.close(figure)
    print("wrote", destination)
