"""独自ロボコン5種のツリーを1か所で定義し、ライブラリごとの形に書き出す.

  trees/kodama/scenarios/<name>.xml  kodama の XML（条件は式、SubTree は引数つき）
  trees/btcpp/scenarios/<name>.xml   BT.CPP の XML（While は ReactiveSequence、If は Sequence の先頭の条件）
  trees/spec/scenarios/<name>.txt    XML を読めないライブラリ向けの記述. SubTree は展開済み. 環境の変化もここに書く

ルールの説明は README を参照. 使い方: python3 scenarios/generate.py（bench/ で実行）
"""

from __future__ import annotations

import os
from dataclasses import dataclass, field
from xml.sax.saxutils import escape, quoteattr

Operand = int | str  # 整数か変数名

# ----------------------------------------------------------------------------
# ツリーの部品


@dataclass
class Node:
    pass


@dataclass
class Composite(Node):
    kind: str  # seq（Running の子から再開）/ sel / par（全部の子の成功を待つ）
    children: list[Node]


def Seq(*children: Node) -> Composite:
    return Composite("seq", list(children))


def Sel(*children: Node) -> Composite:
    return Composite("sel", list(children))


def Par(*children: Node) -> Composite:
    return Composite("par", list(children))


Condition = tuple[str, str, Operand]  # (変数, 比較, 値)


@dataclass
class Guard(Node):
    """条件を毎 tick 確かめ、崩れたら子を止めて Failure. 子が終われば終わる"""
    conditions: list[Condition]
    child: Node


@dataclass
class If(Node):
    """入るときだけ条件を確かめ、偽なら Failure"""
    conditions: list[Condition]
    child: Node


@dataclass
class Retry(Node):
    attempts: int
    child: Node


@dataclass
class Work(Node):
    """ticks tick かけて終わる動作（移動・射出など）. hold が 0 でない間は進まない"""
    ticks: Operand
    hold: str | None = None


@dataclass
class Wait(Node):
    """flag が正になるまで Running. budget tick 待っても来なければ Failure"""
    flag: str
    budget: int


@dataclass
class Try(Node):
    """ticks tick かけて試し、1回おきに失敗する（つかむ・読み取る）"""
    ticks: int


@dataclass
class Compute(Node):
    """すぐ終わる計算. out = (a * 7 + b) % mod. kodama では SyncAction"""
    out: str
    a: Operand
    b: Operand
    mod: int


@dataclass
class Charge(Node):
    """level を 1 tick に 1 ずつ上げ、target に届いたら Success"""
    level: str
    target: int


Assignment = tuple[str, str, Operand]  # (変数, "=" か "+=", 値)


@dataclass
class Set(Node):
    """すぐ終わる代入. kodama・BT.CPP では Script"""
    assignments: list[Assignment]


@dataclass
class Call(Node):
    """SubTree の呼び出し. 引数は変数だけ（引数名 → 呼び出し側の変数）"""
    tree: str
    arguments: dict[str, str]


@dataclass
class SubTree:
    name: str
    parameters: list[str]
    body: Node


@dataclass
class Event:
    """10 tick に1回（センサの更新）、tick の前に変数を書き換える. 引数の単位は更新の回数

    pulse key period phase duration: (c - phase) % period < duration の間 1、ほかは 0
    set key period phase value:      (c - phase) % period == 0 のとき value にする
    cycle key period v...:           v[(c / period) % len(v)]
    clock key period:                c % period
    drain key amount minimum:        amount 減らす（minimum より下げない）
    """
    kind: str
    key: str
    arguments: list[int]


@dataclass
class Contest:
    name: str
    title: str
    comment: str
    variables: dict[str, int]
    events: list[Event]
    score: str
    root: Node
    subtrees: list[SubTree] = field(default_factory=list)


# ----------------------------------------------------------------------------
# 5つのルール

MATCH = 1800  # 1試合 3分 = 18000 tick = センサの更新 1800 回


def shooter() -> Contest:
    """① 玉入れシューター: 固定の射出機. 装填された玉を、点灯中の的に撃つ"""
    root = Guard([("pause", "==", 0)], Seq(
        Wait("loaded", 200),
        Compute("target", "lit", 0, 3),  # 点灯中の的を選ぶ
        Work(6),  # 狙う
        Work(3),  # 撃つ
        Set([("loaded", "=", 0), ("shots", "+=", 1)]),
        Sel(
            If([("target", "==", "lit")], Set([("score", "+=", 1)])),
            Set([("misses", "+=", 1)]),
        ),
    ))
    return Contest(
        "shooter", "Shooter",
        "① 玉入れシューター（小）. 装填（loaded）を待ち、点灯中の的（lit）を選んで狙い、撃つ. 一時停止（pause）の間は止まる",
        {"pause": 0, "loaded": 0, "lit": 0, "target": 0, "shots": 0, "misses": 0, "score": 0},
        [
            Event("pulse", "pause", [300, 150, 5]),
            Event("set", "loaded", [4, 0, 1]),
            Event("cycle", "lit", [50, 0, 1, 2]),
        ],
        "score", root)


def relay() -> Contest:
    """② ライントレース・リレー: 12 か所のチェックポイントを順に回り、各地点でバトンを読んで記録する"""
    legs: list[Node] = [Set([("leg", "=", 0), ("sum", "=", 0)])]
    for leg in range(12):
        legs += [
            Compute("next", "leg", leg, 16),  # 次の地点を計算
            Work(8, hold="obstacle"),  # 移動. 障害物の間は止まる
            Compute("reading", "signal", leg, 10),  # バトンを読む
            Set([("sum", "+=", "reading"), ("leg", "+=", 1)]),  # 記録
        ]
    legs.append(Set([("score", "+=", 1)]))
    root = Guard([("clock", "<", 1700)], Seq(*legs))
    return Contest(
        "relay", "Relay",
        "② ライントレース・リレー（小〜中）. 12 か所を順に回り、各地点で次の地点の計算・移動・バトンの読み取り・記録をする. "
        "障害物（obstacle）の間は止まり、制限時間（clock）を過ぎたら走らない",
        {"obstacle": 0, "signal": 0, "clock": 0, "leg": 0, "sum": 0, "next": 0, "reading": 0, "score": 0},
        [
            Event("pulse", "obstacle", [23, 7, 2]),
            Event("cycle", "signal", [1, 3, 1, 4, 1, 5, 9, 2, 6]),
            Event("clock", "clock", [MATCH]),
        ],
        "score", root)


def treasure() -> Contest:
    """③ 宝探し: 16 マスを順に調べ、宝を見つけたら持ち帰る. 電池が減ったら充電に戻る"""
    def cell(index: int) -> Node:
        return Seq(
            Compute("heading", index, 3, 8),
            Work(3 + index % 4),  # マスへ移動
            Retry(3, Try(2)),  # 調べる. 失敗したらやり直す
            If([("treasure", "==", index)], Work(4)),  # 宝があれば掘る. なければ次のマス
        )

    root = Sel(
        Guard([("battery", ">=", 30)], Seq(
            Sel(*[cell(index) for index in range(16)]),
            Work(12),  # 持ち帰る
            Set([("score", "+=", 1)]),
        )),
        Seq(Work(6), Charge("battery", 90)),
    )
    return Contest(
        "treasure", "Treasure",
        "③ 宝探し（中）. 16 マスを順に調べ（失敗したら3回まで再試行）、宝（treasure）のマスで掘って持ち帰る. "
        "電池（battery）が 30 を切ったら中断して充電する",
        {"battery": 100, "treasure": 0, "heading": 0, "score": 0},
        [
            Event("drain", "battery", [1, 0]),
            Event("cycle", "treasure", [600, 5, 12, 3, 9, 14, 0, 7, 10]),
        ],
        "score", root)


def factory() -> Contest:
    """④ 工場ライン: 5 本のラインで、コンベア・仕分け・検査を同時に動かす"""
    lines = 5
    colors = 4
    variables = {"belt": 0, "sorted": 0, "swaps": 0, "passed": 0, "rejected": 0}
    events: list[Event] = []

    def line(number: int) -> Node:
        jam, part, color, pick, arm, speed, inspect, quality = (
            f"{name}{number}" for name in ("jam", "part", "color", "pick", "arm", "speed", "inspect", "quality"))
        for key in (jam, part, color, pick, arm, speed, inspect, quality):
            variables[key] = 0
        events.extend([
            Event("pulse", jam, [41, 5 + number, 2]),
            Event("set", part, [5, number, 1]),
            Event("cycle", color, [3] + [(value + number) % colors for value in (0, 1, 2, 3, 1, 0, 2, 3)]),
            Event("set", inspect, [9, 2 * number, 1]),
        ])

        def box(target: int) -> Node:
            count = f"count{number}_{target}"
            variables[count] = 0
            return Seq(
                Compute(arm, target, number, 4),  # アームの姿勢を計算
                Work(2 + target),  # 箱の上へ
                Sel(
                    If([(count, "<", 8)], Set([(count, "+=", 1), ("sorted", "+=", 1)])),
                    Seq(Work(6), Set([(count, "=", 1), ("swaps", "+=", 1)])),  # 満杯なら箱を交換
                ),
            )

        conveyor = Seq(Compute(speed, part, number, 5), Work(4, hold=jam), Set([("belt", "+=", 1)]))
        sorter = Seq(
            Wait(part, 60),
            Set([(part, "=", 0), (pick, "=", color)]),
            Sel(*[If([(pick, "==", target)], box(target)) for target in range(colors - 1)], box(colors - 1)),
        )
        inspector = Seq(
            Wait(inspect, 100),
            Set([(inspect, "=", 0)]),
            Retry(3, Try(2)),  # 撮影. 失敗したらやり直す
            Compute(quality, pick, number, 10),
            Sel(If([(quality, ">", 2)], Set([("passed", "+=", 1)])), Set([("rejected", "+=", 1)])),
        )
        return Par(conveyor, sorter, inspector)

    root = Par(*[line(number) for number in range(lines)])
    return Contest(
        "factory", "Factory",
        "④ 工場ライン（大）. 5 本のラインそれぞれで、コンベア・色の仕分け（4色. 満杯の箱は交換）・検査を同時に動かす",
        variables, events, "sorted", root)


def team() -> Contest:
    """⑤ 総合チーム戦: 自動フェーズ・回収フェーズ・終盤の駐車. 64 ゾーンから回収し、30 項目の故障を毎 tick 見張る"""
    zones = 64
    faults = 30
    variables = {
        "pause": 0, "clock": 0, "battery": 100, "opponent": 0, "carry": 0, "zone": 0, "path": 0, "seen": 0,
        "parked": 0, "auto": 0, "trips": 0, "score": 0,
    }
    events = [
        Event("pulse", "pause", [900, 450, 10]),
        Event("clock", "clock", [MATCH]),
        Event("drain", "battery", [1, 0]),
        Event("pulse", "opponent", [31, 3, 4]),
        Event("set", "parked", [MATCH, 0, 0]),
    ]
    for index in range(faults):
        variables[f"fault{index}"] = 0
        events.append(Event("pulse", f"fault{index}", [3000, 97 * index, 2]))

    zone_tree = SubTree("Zone", ["ball", "dist", "carry", "opponent", "path", "seen"], Seq(
        Compute("path", "dist", 1, 16),  # 経路を計算
        Work("dist", hold="opponent"),  # ゾーンへ. 相手が近い間は止まる
        Sel(If([("ball", ">", 0)], Set([("seen", "+=", 1)])), Wait("ball", 30)),  # 玉がなければ補充を待つ
        Retry(3, Try(2)),  # つかむ
        Set([("ball", "=", 0), ("carry", "+=", 1)]),
        Compute("path", "carry", 2, 16),
        Work(2),  # 離れる
    ))

    zone_calls: list[Node] = []
    for index in range(zones):
        ball, dist = f"ball{index}", f"dist{index}"
        variables[ball] = 0
        variables[dist] = 4 + index % 7
        events.append(Event("set", ball, [40, index % 40, 1]))
        zone_calls.append(If([("zone", "==", index)], Call("Zone", {
            "ball": ball, "dist": dist, "carry": "carry", "opponent": "opponent", "path": "path", "seen": "seen"})))

    deliver = Seq(Work(15, hold="opponent"), Retry(2, Try(3)), Set([("score", "+=", "carry"), ("carry", "=", 0)]))
    collect = Seq(
        Compute("zone", "clock", "carry", zones),  # 行くゾーンを決める
        Sel(*zone_calls),
        Sel(If([("carry", ">=", 3)], deliver), Set([("trips", "+=", 1)])),
    )
    autonomous: list[Node] = []
    for step in range(16):
        autonomous += [Compute("path", step, 5, 16), Work(4), Set([("auto", "+=", 1)])]
    endgame = Sel(
        If([("parked", "==", 1)], Work(10)),
        Seq(Work(20), Set([("parked", "=", 1), ("score", "+=", 5)])),
    )
    root = Guard([("pause", "==", 0)] + [(f"fault{index}", "==", 0) for index in range(faults)], Sel(
        If([("clock", ">=", 1650)], endgame),
        If([("clock", "<", 150)], Seq(*autonomous)),
        Guard([("battery", ">=", 30)], collect),
        Seq(Work(8), Charge("battery", 90)),
    ))
    return Contest(
        "team", "Team",
        "⑤ 総合チーム戦（特大）. 自動フェーズ（最初の 15 秒）・回収フェーズ（64 ゾーン、各ゾーンは SubTree）・終盤の駐車. "
        "一時停止と 30 項目の故障（fault*）を毎 tick 見張り、電池が減ったら充電する",
        variables, events, "score", root, [zone_tree])


CONTESTS = [shooter, relay, treasure, factory, team]

# ----------------------------------------------------------------------------
# 書き出し

KODAMA_OPERATORS = {"==": "==", "!=": "!=", "<": "<", "<=": "<=", ">": ">", ">=": ">="}
BTCPP_CONDITIONS = {"==": "Eq", "!=": "Ne", "<": "Lt", "<=": "Le", ">": "Gt", ">=": "Ge"}


def port(value: Operand) -> str:
    return "{" + value + "}" if isinstance(value, str) else str(value)


def leaf_attributes(node: Node) -> tuple[str, dict[str, str]]:
    """kodama・BT.CPP で共通の葉の要素名と属性"""
    if isinstance(node, Work):
        return "Work", {"ticks": port(node.ticks), "hold": port(node.hold) if node.hold else "0"}
    if isinstance(node, Wait):
        return "WaitFor", {"flag": port(node.flag), "budget": str(node.budget)}
    if isinstance(node, Try):
        return "Try", {"ticks": str(node.ticks)}
    if isinstance(node, Compute):
        return "Compute", {"out": port(node.out), "a": port(node.a), "b": port(node.b), "mod": str(node.mod)}
    if isinstance(node, Charge):
        return "ChargeTo", {"level": port(node.level), "target": str(node.target)}
    raise TypeError(node)


def element(name: str, attributes: dict[str, str], indent: str, children: list[str] | None = None) -> list[str]:
    text = indent + "<" + name + "".join(f" {key}={quoteattr(value)}" for key, value in attributes.items())
    if children is None:
        return [text + "/>"]
    return [text + ">"] + children + [indent + "</" + name + ">"]


def script(assignments: list[Assignment]) -> str:
    return "; ".join(f"{key} {operator} {value}" for key, operator, value in assignments)


def kodama_expression(conditions: list[Condition]) -> str:
    return " && ".join(f"{key} {KODAMA_OPERATORS[operator]} {value}" for key, operator, value in conditions)


def kodama_lines(node: Node, indent: str) -> list[str]:
    inner = indent + "  "
    if isinstance(node, Composite):
        name = {"seq": "Sequence", "sel": "Fallback", "par": "ParallelAll"}[node.kind]
        return element(name, {}, indent, [line for child in node.children for line in kodama_lines(child, inner)])
    if isinstance(node, Guard):
        attributes = {"if": kodama_expression(node.conditions), "loop_count": "1"}
        return element("While", attributes, indent, kodama_lines(node.child, inner))
    if isinstance(node, If):
        return element("If", {"if": kodama_expression(node.conditions), "else": "Failure"}, indent, kodama_lines(node.child, inner))
    if isinstance(node, Retry):
        return element("Retry", {"attempts": str(node.attempts)}, indent, kodama_lines(node.child, inner))
    if isinstance(node, Set):
        return element("Script", {"code": script(node.assignments)}, indent)
    if isinstance(node, Call):
        return element("SubTree", {"id": node.tree, **{key: port(value) for key, value in node.arguments.items()}}, indent)
    name, attributes = leaf_attributes(node)
    return element(name, attributes, indent)


def btcpp_conditions(conditions: list[Condition], indent: str) -> list[str]:
    return [line for key, operator, value in conditions
            for line in element(BTCPP_CONDITIONS[operator], {"a": port(key), "b": port(value)}, indent)]


def btcpp_lines(node: Node, indent: str) -> list[str]:
    inner = indent + "  "
    if isinstance(node, Composite):
        if node.kind == "par":
            return element("ParallelAll", {"max_failures": "1"}, indent,
                           [line for child in node.children for line in btcpp_lines(child, inner)])
        name = {"seq": "Sequence", "sel": "Fallback"}[node.kind]
        return element(name, {}, indent, [line for child in node.children for line in btcpp_lines(child, inner)])
    if isinstance(node, Guard):
        return element("ReactiveSequence", {}, indent, btcpp_conditions(node.conditions, inner) + btcpp_lines(node.child, inner))
    if isinstance(node, If):
        return element("Sequence", {}, indent, btcpp_conditions(node.conditions, inner) + btcpp_lines(node.child, inner))
    if isinstance(node, Retry):
        return element("RetryUntilSuccessful", {"num_attempts": str(node.attempts)}, indent, btcpp_lines(node.child, inner))
    if isinstance(node, Set):
        return element("Script", {"code": script(node.assignments)}, indent)
    if isinstance(node, Call):
        return element("SubTree", {"ID": node.tree, **{key: port(value) for key, value in node.arguments.items()}}, indent)
    name, attributes = leaf_attributes(node)
    return element(name, attributes, indent)


def operand(value: Operand) -> str:
    return "$" + value if isinstance(value, str) else str(value)


def spec_lines(node: Node, subtrees: dict[str, SubTree], rename: dict[str, str]) -> list[str]:
    """前順に1行1ノード. 合成ノードは子の数を書き、続く行が子. SubTree は変数名を付け替えて展開する"""
    def key(name: str) -> str:
        return rename.get(name, name)

    def value(item: Operand) -> str:
        return operand(key(item)) if isinstance(item, str) else str(item)

    def conditions(items: list[Condition]) -> str:
        return f"{len(items)} " + " ".join(f"{key(name)} {operator} {value(item)}" for name, operator, item in items)

    if isinstance(node, Composite):
        return [f"{node.kind} {len(node.children)}"] + [line for child in node.children for line in spec_lines(child, subtrees, rename)]
    if isinstance(node, Guard):
        return [f"guard {conditions(node.conditions)}"] + spec_lines(node.child, subtrees, rename)
    if isinstance(node, If):
        return [f"if {conditions(node.conditions)}"] + spec_lines(node.child, subtrees, rename)
    if isinstance(node, Retry):
        return [f"retry {node.attempts}"] + spec_lines(node.child, subtrees, rename)
    if isinstance(node, Work):
        return [f"work {value(node.ticks)} {key(node.hold) if node.hold else '-'}"]
    if isinstance(node, Wait):
        return [f"wait {key(node.flag)} {node.budget}"]
    if isinstance(node, Try):
        return [f"try {node.ticks}"]
    if isinstance(node, Compute):
        return [f"compute {key(node.out)} {value(node.a)} {value(node.b)} {node.mod}"]
    if isinstance(node, Charge):
        return [f"charge {key(node.level)} {node.target}"]
    if isinstance(node, Set):
        return [f"set {len(node.assignments)} " + " ".join(f"{key(name)} {operator} {value(item)}" for name, operator, item in node.assignments)]
    if isinstance(node, Call):
        subtree = subtrees[node.tree]
        inner = {parameter: key(node.arguments[parameter]) for parameter in subtree.parameters}
        return spec_lines(subtree.body, subtrees, inner)
    raise TypeError(node)


def count(node: Node, subtrees: dict[str, SubTree]) -> int:
    """SubTree を展開したノードの数. 条件は数えない"""
    if isinstance(node, Composite):
        return 1 + sum(count(child, subtrees) for child in node.children)
    if isinstance(node, (Guard, If, Retry)):
        return 1 + count(node.child, subtrees)
    if isinstance(node, Call):
        return count(subtrees[node.tree].body, subtrees)
    return 1


def variable_lines(names: dict[str, int], indent: str) -> list[str]:
    return [f'{indent}<Variable name="{name}" type="int" initial_value="{value}"/>' for name, value in names.items()]


def write(path: str, lines: list[str]) -> None:
    os.makedirs(os.path.dirname(path), exist_ok=True)
    with open(path, "w") as file:
        file.write("\n".join(lines) + "\n")


def generate(contest: Contest, directory: str) -> None:
    subtrees = {subtree.name: subtree for subtree in contest.subtrees}
    header = '<?xml version="1.0"?>'
    comment = f"<!-- {escape(contest.comment)}. bench/scenarios/generate.py で生成 -->"

    kodama = [header, comment, "<Kodama>", f'  <Tree id="{contest.title}">']
    kodama += variable_lines(contest.variables, "    ")
    kodama += [""] + kodama_lines(contest.root, "    ") + ["  </Tree>"]
    for subtree in contest.subtrees:
        kodama += ["", f'  <Tree id="{subtree.name}">']
        kodama += variable_lines({name: 0 for name in subtree.parameters}, "    ")
        kodama += [""] + kodama_lines(subtree.body, "    ") + ["  </Tree>"]
    kodama.append("</Kodama>")
    write(f"{directory}/trees/kodama/scenarios/{contest.name}.xml", kodama)

    btcpp = [header, comment, f'<root BTCPP_format="4" main_tree_to_execute="{contest.title}">', f'  <BehaviorTree ID="{contest.title}">']
    btcpp += btcpp_lines(contest.root, "    ") + ["  </BehaviorTree>"]
    for subtree in contest.subtrees:
        btcpp += ["", f'  <BehaviorTree ID="{subtree.name}">'] + btcpp_lines(subtree.body, "    ") + ["  </BehaviorTree>"]
    btcpp.append("</root>")
    write(f"{directory}/trees/btcpp/scenarios/{contest.name}.xml", btcpp)

    spec = [f"# {contest.comment}. bench/scenarios/generate.py で生成", f"contest {contest.name}", f"score {contest.score}"]
    spec += [f"var {name} {value}" for name, value in contest.variables.items()]
    spec += [f"event {event.kind} {event.key} " + " ".join(str(value) for value in event.arguments) for event in contest.events]
    spec += ["tree"] + spec_lines(contest.root, subtrees, {})
    write(f"{directory}/trees/spec/scenarios/{contest.name}.txt", spec)

    print(f"{contest.name}: {count(contest.root, subtrees)} nodes")


def main() -> None:
    directory = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
    for make in CONTESTS:
        generate(make(), directory)


if __name__ == "__main__":
    main()
