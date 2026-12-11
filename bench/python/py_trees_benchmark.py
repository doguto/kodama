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


class Increment(py_trees.behaviour.Behaviour):
    """kodama・BT.CPP の Script "x += 1" に当たる. py_trees にはスクリプトがないので Python で書く"""

    def __init__(self, key: str):
        super().__init__(name=f"Increment({key})")
        self.key = key
        self.blackboard = self.attach_blackboard_client()
        self.blackboard.register_key(key=key, access=Access.WRITE)

    def update(self) -> Status:
        self.blackboard.set(self.key, self.blackboard.get(self.key) + 1)
        return Status.SUCCESS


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


# ---- 独自ロボコン（trees/spec/contests/）. 仕様は bench/contests/generate.py が書き、src/common/contest.hpp と同じに読む ----

SPEC_DIRECTORY = Path(__file__).resolve().parent.parent / "trees" / "spec" / "contests"
CONTESTS = ("shooter", "relay", "treasure", "factory", "team")
COMPARE = {"==": lambda a, b: a == b, "!=": lambda a, b: a != b, "<": lambda a, b: a < b,
           "<=": lambda a, b: a <= b, ">": lambda a, b: a > b, ">=": lambda a, b: a >= b}


class Spec:
    def __init__(self, name: str):
        self.name = name
        self.score = ""
        self.variables: dict[str, int] = {}
        self.events: list[tuple[str, str, list[int]]] = []
        lines = [line.split() for line in (SPEC_DIRECTORY / f"{name}.txt").read_text().splitlines()
                 if line and not line.startswith("#")]
        index = 0
        while lines[index][0] != "tree":
            head, *rest = lines[index]
            if head == "score":
                self.score = rest[0]
            elif head == "var":
                self.variables[rest[0]] = int(rest[1])
            elif head == "event":
                self.events.append((rest[0], rest[1], [int(value) for value in rest[2:]]))
            index += 1
        self.lines = lines[index + 1:]

    def apply_events(self, change: int, blackboard: "Blackboard") -> None:
        """src/common/contest.hpp の apply_events と同じ"""
        for kind, key, argument in self.events:
            if kind == "pulse":
                blackboard.set(key, 1 if (change - argument[1]) % argument[0] < argument[2] else 0)
            elif kind == "set":
                if (change - argument[1]) % argument[0] == 0:
                    blackboard.set(key, argument[2])
            elif kind == "cycle":
                blackboard.set(key, argument[1 + (change // argument[0]) % (len(argument) - 1)])
            elif kind == "clock":
                blackboard.set(key, change % argument[0])
            elif kind == "drain":
                blackboard.set(key, max(argument[1], blackboard.get(key) - argument[0]))


def operand_keys(*tokens: str) -> list[str]:
    return [token[1:] for token in tokens if token.startswith("$")]


class ContestLeaf(py_trees.behaviour.Behaviour):
    """変数を読み書きする葉. $key は変数、それ以外は数"""

    def __init__(self, name: str, reads: list[str], writes: list[str]):
        super().__init__(name=name)
        self.blackboard = self.attach_blackboard_client()
        for key in set(reads) - set(writes):
            self.blackboard.register_key(key=key, access=Access.READ)
        for key in set(writes):
            self.blackboard.register_key(key=key, access=Access.WRITE)

    def value(self, token: str) -> int:
        return self.blackboard.get(token[1:]) if token.startswith("$") else int(token)


class Conditions(ContestLeaf):
    """条件をすべて満たせば Success"""

    def __init__(self, conditions: list[tuple[str, str, str]]):
        super().__init__("Conditions", [key for key, _, _ in conditions] + operand_keys(*[value for _, _, value in conditions]), [])
        self.conditions = [(key, COMPARE[op], value) for key, op, value in conditions]

    def update(self) -> Status:
        for key, compare, value in self.conditions:
            if not compare(self.blackboard.get(key), self.value(value)):
                return Status.FAILURE
        return Status.SUCCESS


class Work(ContestLeaf):
    """ticks tick かけて終わる動作. hold が 0 でない間は進まない"""

    def __init__(self, ticks: str, hold: str):
        super().__init__("Work", operand_keys(ticks) + ([hold] if hold != "-" else []), [])
        self.ticks = ticks
        self.hold = hold if hold != "-" else ""
        self.elapsed = 0

    def initialise(self) -> None:
        self.elapsed = 0

    def update(self) -> Status:
        if self.hold and self.blackboard.get(self.hold) != 0:
            return Status.RUNNING
        self.elapsed += 1
        return Status.SUCCESS if self.elapsed >= self.value(self.ticks) else Status.RUNNING


class WaitFor(ContestLeaf):
    """flag が正になるまで待つ. budget tick 待っても来なければ失敗"""

    def __init__(self, flag: str, budget: int):
        super().__init__("WaitFor", [flag], [])
        self.flag = flag
        self.budget = budget
        self.waited = 0

    def initialise(self) -> None:
        self.waited = 0

    def update(self) -> Status:
        if self.blackboard.get(self.flag) > 0:
            return Status.SUCCESS
        self.waited += 1
        return Status.FAILURE if self.waited >= self.budget else Status.RUNNING


class Try(ContestLeaf):
    """ticks tick かけて試し、1回おきに失敗する"""

    def __init__(self, ticks: int):
        super().__init__("Try", [], [])
        self.ticks = ticks
        self.elapsed = 0
        self.attempts = 0

    def initialise(self) -> None:
        self.elapsed = 0

    def update(self) -> Status:
        self.elapsed += 1
        if self.elapsed < self.ticks:
            return Status.RUNNING
        self.attempts += 1
        return Status.FAILURE if self.attempts % 2 == 1 else Status.SUCCESS


class ChargeTo(ContestLeaf):
    """level を 1 tick に 1 ずつ上げ、target に届いたら終わる"""

    def __init__(self, level: str, target: int):
        super().__init__("ChargeTo", [], [level])
        self.level = level
        self.target = target

    def update(self) -> Status:
        level = self.blackboard.get(self.level) + 1
        self.blackboard.set(self.level, level)
        return Status.SUCCESS if level >= self.target else Status.RUNNING


class Compute(ContestLeaf):
    """すぐ終わる計算. out = (a * 7 + b) % mod"""

    def __init__(self, out: str, a: str, b: str, mod: int):
        super().__init__("Compute", operand_keys(a, b), [out])
        self.out, self.a, self.b, self.mod = out, a, b, mod

    def update(self) -> Status:
        self.blackboard.set(self.out, (self.value(self.a) * 7 + self.value(self.b)) % self.mod)
        return Status.SUCCESS


class Assign(ContestLeaf):
    """kodama・BT.CPP の Script に当たる代入. op は = か +="""

    def __init__(self, assignments: list[tuple[str, str, str]]):
        values = [value for _, _, value in assignments]
        super().__init__("Assign", operand_keys(*values), [key for key, _, _ in assignments])
        self.assignments = assignments

    def update(self) -> Status:
        for key, op, value in self.assignments:
            self.blackboard.set(key, self.value(value) + (self.blackboard.get(key) if op == "+=" else 0))
        return Status.SUCCESS


def build_contest(spec: Spec) -> py_trees.behaviour.Behaviour:
    """guard は memory=False の Sequence（BT.CPP の ReactiveSequence）、if は memory=True の Sequence の先頭の条件.
    Parallel・Retry は py_trees のもの. Parallel は子が1つ失敗した時点で失敗し、Retry は次の tick でやり直す"""
    lines = iter(spec.lines)

    def node() -> py_trees.behaviour.Behaviour:
        kind, *words = next(lines)
        if kind in ("seq", "sel", "par"):
            children = [node() for _ in range(int(words[0]))]
            if kind == "seq":
                return py_trees.composites.Sequence(name="Sequence", memory=True, children=children)
            if kind == "sel":
                return py_trees.composites.Selector(name="Selector", memory=True, children=children)
            return py_trees.composites.Parallel(
                name="Parallel", policy=py_trees.common.ParallelPolicy.SuccessOnAll(synchronise=True), children=children)
        if kind in ("guard", "if"):
            count = int(words[0])
            conditions = [tuple(words[1 + 3 * index:4 + 3 * index]) for index in range(count)]
            return py_trees.composites.Sequence(name=kind, memory=kind == "if", children=[Conditions(conditions), node()])
        if kind == "retry":
            return py_trees.decorators.Retry(name="Retry", child=node(), num_failures=int(words[0]))
        if kind == "work":
            return Work(words[0], words[1])
        if kind == "wait":
            return WaitFor(words[0], int(words[1]))
        if kind == "try":
            return Try(int(words[0]))
        if kind == "compute":
            return Compute(words[0], words[1], words[2], int(words[3]))
        if kind == "charge":
            return ChargeTo(words[0], int(words[1]))
        if kind == "set":
            count = int(words[0])
            return Assign([tuple(words[1 + 3 * index:4 + 3 * index]) for index in range(count)])
        raise ValueError(f"unknown node: {kind}")

    return node()


def run_contest(spec: Spec, tree: py_trees.trees.BehaviourTree, blackboard: Blackboard) -> dict[str, float]:
    result = latency(200000, 10, tree.tick, lambda change: spec.apply_events(change, blackboard))
    print(f"{spec.name}: py_trees scored {blackboard.get(spec.score)}", file=sys.stderr)
    return result


# py_trees の memory=True の Sequence・Selector は Running の子から再開し（BT.CPP の Sequence・Fallback）、
# memory=False は毎 tick 先頭の子から評価し直す（BT.CPP の ReactiveSequence・ReactiveFallback）
def build(group: str, label: str, size: int) -> py_trees.behaviour.Behaviour | None:
    if group == "leaf":
        return Noop(name="Noop")
    if group == "wide":
        return py_trees.composites.Sequence(name="Sequence", memory=True, children=[Noop(name="Noop") for _ in range(size)])
    if group == "depth" and label == "Sequence":
        node = Running(name="Running")
        for _ in range(size):
            node = py_trees.composites.Sequence(name="Sequence", memory=True, children=[node])
        return node
    if group == "depth" and label == "Check":
        node = Running(name="Running")
        for _ in range(size):
            node = py_trees.composites.Sequence(name="Sequence", memory=False, children=[IsPositive("x"), node])
        return node
    if group == "script":
        return py_trees.composites.Sequence(name="Sequence", memory=True, children=[Increment("x") for _ in range(size)])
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

    # (group, label, n, 根が終わるまで tick した時間（1周）を計るか). 計測するケースは src/main.cpp と同じ
    operations = [("leaf", "Leaf", 0, False)]
    operations += [("wide", "Sequence", size, True) for size in (1, 16, 256, 1024)]
    operations += [("depth", label, size, False) for label in ("Sequence", "Check") for size in (1, 16, 64, 200)]
    operations += [("script", "Sequence", size, True) for size in (1, 16, 64, 256)]
    # py_trees には引数を渡す SubTree の仕組みがないので subtree は対象外

    for group, label, size, until_completion in operations:
        tree_id = f"{label}{size}" if size else label
        blackboard = Blackboard(variables(f"operations/{group}", tree_id))
        tree = py_trees.trees.BehaviourTree(root=build(group, label, size))

        def tick_until_completion() -> None:
            tree.tick()
            while tree.root.status == Status.RUNNING:
                tree.tick()

        nanoseconds = measure(tick_until_completion if until_completion else tree.tick)
        print(f"{group},{label},{size},py_trees,{nanoseconds:.1f},", flush=True)

    for group, file, tree_id, run in (
        ("delivery", "scenarios/delivery", "Delivery", run_delivery),
        ("robot", "scenarios/robot", "Robot", run_robot),
    ):
        blackboard = Blackboard(variables(file, tree_id))
        tree = py_trees.trees.BehaviourTree(root=build(group, "", 0))
        for label, nanoseconds in run(tree, blackboard).items():
            print(f"{group},{label},0,py_trees,{nanoseconds:.1f},", flush=True)

    for name in CONTESTS:
        spec = Spec(name)
        blackboard = Blackboard(spec.variables)
        tree = py_trees.trees.BehaviourTree(root=build_contest(spec))
        for label, nanoseconds in run_contest(spec, tree, blackboard).items():
            print(f"{name},{label},0,py_trees,{nanoseconds:.1f},", flush=True)


if __name__ == "__main__":
    main()
