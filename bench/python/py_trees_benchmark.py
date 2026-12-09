#!/usr/bin/env python3
"""py_trees で bench_compare と同じケースを計測し、同じ形式の CSV を標準出力に書く.

計測の仕方は src/common/measure.hpp と同じ. 変数の初期値は trees/kodama/ の <Variable> から読む.

usage: python3 bench/python/py_trees_benchmark.py > py_trees.csv
"""
import statistics
import sys
import time
import xml.etree.ElementTree as ElementTree
from pathlib import Path

import py_trees
from py_trees.common import Access, Status

TREE_DIRECTORY = Path(__file__).resolve().parent.parent / "trees" / "kodama"


def variables(file: str, tree_id: str) -> dict[str, int]:
    root = ElementTree.parse(TREE_DIRECTORY / f"{file}.xml").getroot()
    tree = next(tree for tree in root.iter("Tree") if tree.get("id") == tree_id)
    return {variable.get("name"): int(variable.get("initial_value", "0")) for variable in tree.iter("Variable")}


class Blackboard:
    """ベンチマーク側から変数を読み書きする"""

    def __init__(self, initial_values: dict[str, int]):
        py_trees.blackboard.Blackboard.clear()
        self.client = py_trees.blackboard.Client(name="benchmark")
        for key, value in initial_values.items():
            self.client.register_key(key=key, access=Access.WRITE)
            self.client.set(key, value)

    def set(self, key: str, value: int) -> None:
        if not self.client.is_registered(key=key):
            self.client.register_key(key=key, access=Access.WRITE)
        self.client.set(key, value)

    def get(self, key: str) -> int:
        return self.client.get(key)


class Noop(py_trees.behaviour.Behaviour):
    def update(self) -> Status:
        return Status.SUCCESS


class Running(py_trees.behaviour.Behaviour):
    def update(self) -> Status:
        return Status.RUNNING


class IsPositive(py_trees.behaviour.Behaviour):
    def __init__(self, key: str):
        super().__init__(name=f"IsPositive({key})")
        self.key = key
        self.blackboard = self.attach_blackboard_client()
        self.blackboard.register_key(key=key, access=Access.READ)

    def update(self) -> Status:
        return Status.SUCCESS if self.blackboard.get(self.key) > 0 else Status.FAILURE


class Alternate(py_trees.behaviour.Behaviour):
    """Success と Failure を交互に返す"""

    def __init__(self):
        super().__init__(name="Alternate")
        self.succeeded = False

    def update(self) -> Status:
        self.succeeded = not self.succeeded
        return Status.SUCCESS if self.succeeded else Status.FAILURE


class ReadInteger(py_trees.behaviour.Behaviour):
    def __init__(self, key: str):
        super().__init__(name="ReadInteger")
        self.key = key
        self.sink = 0
        self.blackboard = self.attach_blackboard_client()
        self.blackboard.register_key(key=key, access=Access.READ)

    def update(self) -> Status:
        self.sink += self.blackboard.get(self.key)
        return Status.SUCCESS


class WriteInteger(py_trees.behaviour.Behaviour):
    def __init__(self, key: str):
        super().__init__(name="WriteInteger")
        self.key = key
        self.count = 0
        self.blackboard = self.attach_blackboard_client()
        self.blackboard.register_key(key=key, access=Access.WRITE)

    def update(self) -> Status:
        self.count += 1
        self.blackboard.set(self.key, self.count)
        return Status.SUCCESS


class IsBatteryLow(py_trees.behaviour.Behaviour):
    def __init__(self, threshold: int):
        super().__init__(name="IsBatteryLow")
        self.threshold = threshold
        self.blackboard = self.attach_blackboard_client()
        self.blackboard.register_key(key="battery", access=Access.READ)

    def update(self) -> Status:
        return Status.SUCCESS if self.blackboard.battery < self.threshold else Status.FAILURE


class Counter(py_trees.behaviour.Behaviour):
    """入ってから limit 回目の tick で Success"""

    def __init__(self, limit: int):
        super().__init__(name="Counter")
        self.limit = limit
        self.count = 0

    def initialise(self) -> None:
        self.count = 0

    def update(self) -> Status:
        self.count += 1
        return Status.SUCCESS if self.count >= self.limit else Status.RUNNING


class MoveTo(py_trees.behaviour.Behaviour):
    """goal へ ticks tick かけて移動する"""

    def __init__(self, goal: str, ticks: int):
        super().__init__(name=f"MoveTo({goal})")
        self.goal = goal
        self.ticks = ticks
        self.target = ""
        self.elapsed = 0

    def initialise(self) -> None:
        self.target = self.goal
        self.elapsed = 0

    def update(self) -> Status:
        self.elapsed += 1
        return Status.SUCCESS if self.elapsed >= self.ticks else Status.RUNNING


class WaitForItem(py_trees.behaviour.Behaviour):
    def __init__(self):
        super().__init__(name="WaitForItem")
        self.blackboard = self.attach_blackboard_client()
        self.blackboard.register_key(key="item_visible", access=Access.READ)

    def update(self) -> Status:
        return Status.SUCCESS if self.blackboard.item_visible > 0 else Status.RUNNING


class Grasp(py_trees.behaviour.Behaviour):
    """Retry を通るように、1回おきに失敗する"""

    def __init__(self):
        super().__init__(name="Grasp")
        self.attempts = 0
        self.blackboard = self.attach_blackboard_client()
        self.blackboard.register_key(key="holding", access=Access.WRITE)

    def update(self) -> Status:
        self.attempts += 1
        if self.attempts % 2 == 1:
            return Status.FAILURE
        self.blackboard.holding = 1
        return Status.SUCCESS


class Charge(py_trees.behaviour.Behaviour):
    """battery が target になるまで charging を立てる. 電池を増やすのはベンチマーク側"""

    def __init__(self, target: int):
        super().__init__(name="Charge")
        self.target = target
        self.blackboard = self.attach_blackboard_client()
        self.blackboard.register_key(key="battery", access=Access.READ)
        self.blackboard.register_key(key="charging", access=Access.WRITE)

    def update(self) -> Status:
        done = self.blackboard.battery >= self.target
        self.blackboard.charging = 0 if done else 1
        return Status.SUCCESS if done else Status.RUNNING

    def terminate(self, new_status: Status) -> None:
        if new_status == Status.INVALID:
            self.blackboard.charging = 0


class FinishDelivery(py_trees.behaviour.Behaviour):
    """kodama・BT.CPP の Script "holding = 0; delivered += 1" に当たる"""

    def __init__(self):
        super().__init__(name="FinishDelivery")
        self.blackboard = self.attach_blackboard_client()
        self.blackboard.register_key(key="holding", access=Access.WRITE)
        self.blackboard.register_key(key="delivered", access=Access.WRITE)

    def update(self) -> Status:
        self.blackboard.holding = 0
        self.blackboard.delivered += 1
        return Status.SUCCESS


# py_trees の memory=True の Sequence・Selector は Running の子から再開し（BT.CPP の Sequence・Fallback）、
# memory=False は毎 tick 先頭の子から評価し直す（BT.CPP の ReactiveSequence・ReactiveFallback）
def build(group: str, label: str, size: int) -> py_trees.behaviour.Behaviour | None:
    if group == "traverse" and label == "Leaf":
        return Noop(name="Noop")
    if group == "traverse" and label == "Wide":
        return py_trees.composites.Sequence(name="Sequence", memory=True, children=[Noop(name="Noop") for _ in range(size)])
    if group in ("traverse", "resume") and label == "Deep":
        node = Noop(name="Noop") if group == "traverse" else Running(name="Running")
        for _ in range(size):
            node = py_trees.composites.Sequence(name="Sequence", memory=True, children=[node])
        return node
    if group == "guard" and label in ("Sequence", "Reactive"):
        children = [IsPositive("x") for _ in range(size)] + [Running(name="Running")]
        return py_trees.composites.Sequence(name="Sequence", memory=label == "Sequence", children=children)
    if group == "port" and label == "ReadBlackboard":
        return ReadInteger("k")
    if group == "port" and label == "Write":
        return WriteInteger("written")
    if group == "lifecycle" and label == "StartAndSucceed":
        return Counter(1)
    if group == "lifecycle" and label == "Halt":
        return py_trees.composites.Sequence(name="Sequence", memory=False, children=[Alternate(), Running(name="Running")])
    if group == "decorator" and label == "TimeoutNoop":
        return py_trees.decorators.Timeout(name="Timeout", child=Noop(name="Noop"), duration=100.0)
    if group == "delivery":
        pick_up = py_trees.composites.Sequence(name="PickUp", memory=True, children=[
            MoveTo("conveyor", 40),
            py_trees.decorators.Timeout(name="Timeout", child=WaitForItem(), duration=3.0),
            py_trees.decorators.Retry(name="Retry", child=Grasp(), num_failures=3),
        ])
        recharge = py_trees.composites.Sequence(name="Recharge", memory=True, children=[
            MoveTo("dock", 30),
            Charge(90),
        ])
        deliver = py_trees.composites.Sequence(name="Deliver", memory=True, children=[
            # 運んでいる途中で充電に割り込まれたら、拾い直さない
            py_trees.composites.Selector(name="PickUpUnlessHolding", memory=True, children=[IsPositive("holding"), pick_up]),
            MoveTo("shelf", 40),
            FinishDelivery(),
        ])
        return py_trees.composites.Selector(name="Delivery", memory=True, children=[
            py_trees.composites.Sequence(name="WhileBatteryIsEnough", memory=False, children=[
                py_trees.decorators.Inverter(name="Inverter", child=IsBatteryLow(30)),
                deliver,
            ]),
            recharge,
        ])
    if group == "robot":
        emergency = py_trees.composites.Sequence(
            name="Emergency", memory=False,
            children=[IsPositive(f"e{index}") for index in range(10)] + [Running(name="Running")])
        steps = py_trees.composites.Sequence(name="Steps", memory=True, children=[Counter(10) for _ in range(30)])
        task = py_trees.composites.Sequence(
            name="Task", memory=False, children=[IsPositive(f"c{index}") for index in range(20)] + [steps])
        return py_trees.composites.Selector(name="Robot", memory=False, children=[emergency, task, Running(name="Idle")])
    return None


def measure(tick) -> float:
    """1回あたり約 0.15 秒になる反復回数を決めてから5回計測し、1 tick の時間（ns）の中央値を返す"""
    for _ in range(100):
        tick()
    iterations = 1
    while True:
        started_at = time.perf_counter()
        for _ in range(iterations):
            tick()
        elapsed = time.perf_counter() - started_at
        if elapsed > 0.02:
            iterations = max(1, int(iterations * 0.15 / elapsed))
            break
        iterations *= 4
    nanoseconds = []
    for _ in range(5):
        started_at = time.perf_counter_ns()
        for _ in range(iterations):
            tick()
        nanoseconds.append((time.perf_counter_ns() - started_at) / iterations)
    return statistics.median(nanoseconds)


def latency(ticks: int, sensor_period: int, tick, sensor) -> dict[str, float]:
    """1 tick ずつ時間を測る. sensor(change) は sensor_period tick ごとに tick の前に呼ばれる"""
    for _ in range(2000):
        tick()
    samples = []
    for index in range(ticks):
        if index % sensor_period == 0:
            sensor(index // sensor_period)
        started_at = time.perf_counter_ns()
        tick()
        samples.append(time.perf_counter_ns() - started_at)
    samples.sort()

    def percentile(fraction: float) -> float:
        return samples[min(len(samples) - 1, int(fraction * len(samples)))]

    return {"mean": sum(samples) / len(samples), "p50": percentile(0.5), "p99": percentile(0.99),
            "p99.9": percentile(0.999), "max": samples[-1]}


def run_delivery(tree: py_trees.trees.BehaviourTree, blackboard: Blackboard) -> dict[str, float]:
    state = {"battery": 100, "item_present": False, "holding_before": 0}

    def sensor(change: int) -> None:
        state["battery"] = min(100, max(0, state["battery"] + (3 if blackboard.get("charging") else -1)))
        holding = blackboard.get("holding")
        if holding and not state["holding_before"]:
            state["item_present"] = False
        state["holding_before"] = holding
        if change % 12 == 0:
            state["item_present"] = True
        blackboard.set("battery", state["battery"])
        blackboard.set("item_visible", 1 if state["item_present"] else 0)

    result = latency(200000, 10, tree.tick, sensor)
    print(f"delivery: py_trees delivered {blackboard.get('delivered')}", file=sys.stderr)
    return result


def run_robot(tree: py_trees.trees.BehaviourTree, blackboard: Blackboard) -> dict[str, float]:
    def sensor(change: int) -> None:
        blackboard.set(f"c{change % 20}", 1 + change % 2)
        phase = change % 100
        if phase in (0, 5):
            for index in range(10):
                blackboard.set(f"e{index}", 1 if phase == 0 else 0)

    return latency(200000, 10, tree.tick, sensor)


def main() -> None:
    print("group,label,n,engine,ns,allocations")

    operations = [("traverse", "Leaf", 0)]
    operations += [("traverse", "Wide", size) for size in (1, 16, 256, 1024)]
    operations += [("traverse", "Deep", size) for size in (1, 16, 64, 200)]
    operations += [("resume", "Deep", size) for size in (1, 64, 200)]
    operations += [("guard", label, size) for label in ("Sequence", "Reactive") for size in (1, 16, 64, 256)]
    operations += [("port", label, 0) for label in ("ReadBlackboard", "Write")]
    operations += [("lifecycle", label, 0) for label in ("StartAndSucceed", "Halt")]
    operations += [("decorator", "TimeoutNoop", 0)]

    for group, label, size in operations:
        tree_id = f"{label}{size}" if size else label
        blackboard = Blackboard(variables(f"operations/{group}", tree_id))
        tree = py_trees.trees.BehaviourTree(root=build(group, label, size))
        print(f"{group},{label},{size},py_trees,{measure(tree.tick):.1f},", flush=True)

    for group, file, tree_id, run in (
        ("delivery", "scenarios/delivery", "Delivery", run_delivery),
        ("robot", "scenarios/robot", "Robot", run_robot),
    ):
        blackboard = Blackboard(variables(file, tree_id))
        tree = py_trees.trees.BehaviourTree(root=build(group, "", 0))
        for label, nanoseconds in run(tree, blackboard).items():
            print(f"{group},{label},0,py_trees,{nanoseconds:.1f},", flush=True)


if __name__ == "__main__":
    main()
