import matplotlib

matplotlib.use("Agg")
import matplotlib.patches
import matplotlib.pyplot as plt

KODAMA = "#257de0"
BTCPP = "#f47230"
INK = "#191919"
INK2 = "#666666"
GRID = "#e7e7e7"
AXIS = "#c2c2c2"
BTCPP_NAME = "BehaviorTree.CPP 4.11.1"

plt.rcParams.update({"font.family": "DejaVu Sans", "font.size": 11, "svg.fonttype": "none"})


def fmt(ns: float) -> str:
    if ns >= 1_000_000:
        return f"{ns / 1_000_000:.1f} ms"
    if ns >= 1000:
        return f"{ns / 1000:.1f} μs"
    return f"{ns:.0f} ns" if ns >= 10 else f"{ns:.1f} ns"


def legend_handles():
    return [
        matplotlib.patches.Patch(color=KODAMA, label="kodama"),
        matplotlib.patches.Patch(color=BTCPP, label=BTCPP_NAME),
    ]


def style_axes(ax) -> None:
    ax.grid(axis="y", color=GRID, lw=1)
    ax.set_axisbelow(True)
    for side in ("top", "right", "left"):
        ax.spines[side].set_visible(False)
    ax.spines["bottom"].set_color(AXIS)


def save(fig, dst: str) -> None:
    fig.savefig(dst)
    plt.close(fig)
    print("wrote", dst)
