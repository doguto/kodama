"""README 用: 配達ロボットのツリーの tick 時間を、配達ロボットを書けるライブラリで並べる"""
from .libraries import ENGINES, bars


def tick_latency_chart(rows, destination: str) -> None:
    def times(percentile: str):
        return {row["engine"]: float(row["ns"]) for row in rows if row["group"] == "delivery" and row["label"] == percentile}

    engines = [engine for engine in ENGINES if engine in times("p50")]
    bars(
        "Tick latency on a delivery robot tree (200k ticks)",
        "lower is better",
        [(percentile, times(percentile)) for percentile in ("p50", "p99", "p99.9")],
        destination,
        engines,
    )
