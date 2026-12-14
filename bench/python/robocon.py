"""ロボコンのシナリオ（trees/*/scenarios/ の shooter〜match と同じツリー）を py_trees で回す. 模擬ロボットは robot.py.

ROS 2 のノードで py_trees を使うときと同じ形で書く. 葉はアクションクライアント・サービスクライアントとして Robot を呼び、
センサの値は購読コールバックの代わりにブラックボードへ書く. 毎 tick 条件を確かめる While は EternalGuard、
1回だけ見る If は Selector と CheckBlackboardVariableValue、Script は SetBlackboardVariable で書く
"""
import operator
import sys
import time

import py_trees
from py_trees.common import Access, Status

from robot import GoalStatus, Robot


class RobotAction(py_trees.behaviour.Behaviour):
    """アクションサーバーへゴールを送り、終わるまで待つ. 中断されたらゴールを取り消す"""

    def __init__(self, name: str, robot: Robot):
        super().__init__(name=name)
        self.robot = robot
        self.goal = 0

    def send_goal(self) -> int:
        raise NotImplementedError

    def goal_status(self) -> GoalStatus:
        raise NotImplementedError

    def cancel(self) -> None:
        raise NotImplementedError

    def initialise(self) -> None:
        self.goal = self.send_goal()

    def update(self) -> Status:
        status = self.goal_status()
        if status == GoalStatus.RUNNING:
            return Status.RUNNING
        return Status.SUCCESS if status == GoalStatus.SUCCEEDED else Status.FAILURE

    def terminate(self, new_status: Status) -> None:
        if new_status == Status.INVALID:
            self.cancel()


class NavigateTo(RobotAction):
    """Nav2 の NavigateToPose に当たるアクションクライアント"""

    def __init__(self, robot: Robot, goal: str):
        super().__init__(f"{type(self).__name__}({goal})", robot)
        self.destination = goal

    def send_goal(self) -> int:
        return self.robot.navigate(self.destination)

    def goal_status(self) -> GoalStatus:
        return self.robot.navigation(self.goal)

    def cancel(self) -> None:
        self.robot.cancel_navigation(self.goal)


class LineTrace(NavigateTo):
    """ライン追従のコントローラに当たる. 移動先までラインに沿って走る"""


class Aim(RobotAction):
    """発射機を、ブラックボードの target の的へ向ける"""

    def __init__(self, robot: Robot):
        super().__init__("Aim", robot)
        self.blackboard = self.attach_blackboard_client()
        self.blackboard.register_key(key="target", access=Access.READ)

    def send_goal(self) -> int:
        return self.robot.aim(self.blackboard.target)

    def goal_status(self) -> GoalStatus:
        return self.robot.arm(self.goal)

    def cancel(self) -> None:
        self.robot.cancel_arm(self.goal)


class MoveArm(RobotAction):
    """アームを決まった姿勢にする"""

    def __init__(self, robot: Robot, pose: str):
        super().__init__(f"MoveArm({pose})", robot)
        self.pose = pose

    def send_goal(self) -> int:
        return self.robot.move_arm(self.pose)

    def goal_status(self) -> GoalStatus:
        return self.robot.arm(self.goal)

    def cancel(self) -> None:
        self.robot.cancel_arm(self.goal)


class WaitFor(py_trees.behaviour.Behaviour):
    """センサの値が value（既定は True）になるまで待つ"""

    def __init__(self, signal: str, value: bool = True):
        super().__init__(name=f"WaitFor({signal} == {value})")
        self.signal = signal
        self.value = value
        self.blackboard = self.attach_blackboard_client()
        self.blackboard.register_key(key=signal, access=Access.READ)

    def update(self) -> Status:
        return Status.SUCCESS if self.blackboard.get(self.signal) == self.value else Status.RUNNING


class ChargeBattery(py_trees.behaviour.Behaviour):
    """充電を始め、電池が target になるまで待つ"""

    def __init__(self, robot: Robot, target: int):
        super().__init__(name="Charge")
        self.robot = robot
        self.target = target
        self.blackboard = self.attach_blackboard_client()
        self.blackboard.register_key(key="battery", access=Access.READ)

    def initialise(self) -> None:
        self.robot.set_charging(True)

    def update(self) -> Status:
        return Status.SUCCESS if self.blackboard.battery >= self.target else Status.RUNNING

    def terminate(self, new_status: Status) -> None:
        self.robot.set_charging(False)


class Condition(py_trees.behaviour.Behaviour):
    """複数のキーを見る条件（kodama の If・BT.CPP の _failureIf の式に当たる）. predicate はブラックボードを受け取る"""

    def __init__(self, name: str, keys: list[str], predicate):
        super().__init__(name=name)
        self.predicate = predicate
        self.blackboard = self.attach_blackboard_client()
        for key in keys:
            self.blackboard.register_key(key=key, access=Access.READ)

    def update(self) -> Status:
        return Status.SUCCESS if self.predicate(self.blackboard) else Status.FAILURE


class Copy(py_trees.behaviour.Behaviour):
    """kodama・BT.CPP の Script "key = source" に当たる"""

    def __init__(self, key: str, source: str):
        super().__init__(name=f"{key} = {source}")
        self.key = key
        self.source = source
        self.blackboard = self.attach_blackboard_client()
        self.blackboard.register_key(key=key, access=Access.WRITE)
        self.blackboard.register_key(key=source, access=Access.READ)

    def update(self) -> Status:
        self.blackboard.set(self.key, self.blackboard.get(self.source))
        return Status.SUCCESS


class Increment(py_trees.behaviour.Behaviour):
    """kodama・BT.CPP の Script "count += 1" に当たる"""

    def __init__(self, key: str):
        super().__init__(name=f"Increment({key})")
        self.key = key
        self.blackboard = self.attach_blackboard_client()
        self.blackboard.register_key(key=key, access=Access.WRITE)

    def update(self) -> Status:
        self.blackboard.set(self.key, self.blackboard.get(self.key) + 1)
        return Status.SUCCESS


class Grasp(py_trees.behaviour.Behaviour):
    """グリッパーのサービスを呼んで、今いる場所の物をつかむ"""

    def __init__(self, robot: Robot):
        super().__init__(name="Grasp")
        self.robot = robot

    def update(self) -> Status:
        return Status.SUCCESS if self.robot.grasp() else Status.FAILURE


class Release(py_trees.behaviour.Behaviour):
    def __init__(self, robot: Robot):
        super().__init__(name="Release")
        self.robot = robot

    def update(self) -> Status:
        self.robot.release()
        return Status.SUCCESS


class Shoot(py_trees.behaviour.Behaviour):
    def __init__(self, robot: Robot):
        super().__init__(name="Shoot")
        self.robot = robot

    def update(self) -> Status:
        self.robot.shoot()
        return Status.SUCCESS


class DetectTarget(py_trees.behaviour.Behaviour):
    """カメラの認識サービスを呼び、光っている的をブラックボードの target に書く"""

    def __init__(self, robot: Robot):
        super().__init__(name="DetectTarget")
        self.robot = robot
        self.blackboard = self.attach_blackboard_client()
        self.blackboard.register_key(key="target", access=Access.WRITE)

    def update(self) -> Status:
        self.blackboard.target = self.robot.detect_target()
        return Status.SUCCESS


class DetectColor(py_trees.behaviour.Behaviour):
    """つかんでいるブロックの色をブラックボードの color に書く"""

    def __init__(self, robot: Robot):
        super().__init__(name="DetectColor")
        self.robot = robot
        self.blackboard = self.attach_blackboard_client()
        self.blackboard.register_key(key="color", access=Access.WRITE)

    def update(self) -> Status:
        self.blackboard.color = self.robot.detect_color()
        return Status.SUCCESS


def sequence(name: str, *children: py_trees.behaviour.Behaviour) -> py_trees.composites.Sequence:
    return py_trees.composites.Sequence(name=name, memory=True, children=list(children))


def selector(name: str, *children: py_trees.behaviour.Behaviour) -> py_trees.composites.Selector:
    return py_trees.composites.Selector(name=name, memory=True, children=list(children))


def check(key: str, value, operator=operator.eq) -> py_trees.behaviours.CheckBlackboardVariableValue:
    return py_trees.behaviours.CheckBlackboardVariableValue(
        name=f"{key}?", check=py_trees.common.ComparisonExpression(variable=key, value=value, operator=operator))


def assign(key: str, value) -> py_trees.behaviours.SetBlackboardVariable:
    return py_trees.behaviours.SetBlackboardVariable(name=f"{key} = {value}", variable_name=key, variable_value=value, overwrite=True)


def guard(name: str, key: str | list[str], condition, child: py_trees.behaviour.Behaviour) -> py_trees.decorators.EternalGuard:
    """kodama の While・BT.CPP の ReactiveSequence に当たる. 条件が崩れたら子を中断する. key は条件が見るキー（複数なら list）"""
    return py_trees.decorators.EternalGuard(name=name, child=child, condition=condition,
                                            blackboard_keys=key if isinstance(key, list) else [key])


def parallel(name: str, *children: py_trees.behaviour.Behaviour) -> py_trees.composites.Parallel:
    """kodama・BT.CPP の ParallelAll に当たる. 全部が終わるまで待つ"""
    return py_trees.composites.Parallel(name=name, policy=py_trees.common.ParallelPolicy.SuccessOnAll(), children=list(children))


def retry(child: py_trees.behaviour.Behaviour) -> py_trees.decorators.Retry:
    return py_trees.decorators.Retry(name="Retry", child=child, num_failures=3)


def is_battery_enough(blackboard) -> bool:
    return blackboard.battery >= 30


def forever(child: py_trees.behaviour.Behaviour) -> py_trees.behaviour.Behaviour:
    """止まらずに回り続ける. 失敗のあとも次の tick に最初から"""
    return py_trees.decorators.Repeat(name="Forever", num_success=-1,
                                      child=py_trees.decorators.FailureIsSuccess(name="FailureIsSuccess", child=child))


def recharge(robot: Robot) -> py_trees.behaviour.Behaviour:
    return sequence("Recharge", NavigateTo(robot, "dock"), ChargeBattery(robot, 90))


def shooter(robot: Robot) -> py_trees.behaviour.Behaviour:
    return guard("WhileNoEmergency", "emergency", lambda blackboard: not blackboard.emergency,
                 sequence("Shoot", WaitFor("loaded"), DetectTarget(robot), Aim(robot), Shoot(robot)))


def relay(robot: Robot) -> py_trees.behaviour.Behaviour:
    def leg(checkpoint: str) -> py_trees.behaviour.Behaviour:
        """次のチェックポイントまでライントレースし、信号が青になるのを待つ"""
        return sequence("Leg", LineTrace(robot, checkpoint), WaitFor("green"))

    return guard("WhileInTime", "time_up", lambda blackboard: not blackboard.time_up,
                 sequence("Relay", NavigateTo(robot, "start"), WaitFor("baton"), retry(Grasp(robot)),
                          leg("checkpoint1"), leg("checkpoint2"), leg("checkpoint3"), LineTrace(robot, "goal"), Release(robot)))


def collector(robot: Robot) -> py_trees.behaviour.Behaviour:
    def collect(zone: str, ball: str) -> py_trees.behaviour.Behaviour:
        """ゾーンへ行き、玉があれば拾ってゴールに置く"""
        return sequence("Collect", NavigateTo(robot, zone), selector(
            "IfBall", check(ball, False),
            sequence("PickUp", retry(Grasp(robot)), assign(ball, False), NavigateTo(robot, "goal"), Release(robot))))

    return selector("Collector",
                    guard("WhileBatteryIsEnough", "battery", is_battery_enough,
                          sequence("Round", *(collect(f"zone_{zone}", f"ball_{zone}") for zone in "abcd"))),
                    recharge(robot))


def sorter(robot: Robot) -> py_trees.behaviour.Behaviour:
    def pick(feeder: str, button: str, block: str, jam: str) -> py_trees.behaviour.Behaviour:
        """フィーダーへ行ってブロックをつかむ. 詰まっていたら横のボタンを押して直す. つかめたことをセンサで確かめる"""
        return sequence(
            "Pick",
            parallel("Approach", NavigateTo(robot, feeder), MoveArm(robot, "pick")),
            selector("IfJammed", check(jam, False),
                     sequence("Unjam", NavigateTo(robot, button), MoveArm(robot, "press"), WaitFor(jam, False),
                              parallel("Return", NavigateTo(robot, feeder), MoveArm(robot, "pick")))),
            # 待っている間に詰まったら、やり直す
            guard("WhileNotJammed", jam, lambda blackboard: not blackboard.get(jam), WaitFor(block)),
            retry(Grasp(robot)),
            WaitFor("holding"))

    def identify() -> py_trees.behaviour.Behaviour:
        """色を見る. 分からなければ手首を回して見直す（2回まで）"""
        return sequence(
            "Identify", DetectColor(robot),
            selector("IfUnknown", check("color", "unknown", operator.ne),
                     sequence("Retry", MoveArm(robot, "rotate"), DetectColor(robot),
                              selector("IfUnknown", check("color", "unknown", operator.ne),
                                       sequence("Retry", MoveArm(robot, "rotate"), DetectColor(robot))))))

    def swap_bin(bin: str, count: str) -> py_trees.behaviour.Behaviour:
        """満杯の箱を置き場へ戻し、空き箱を持ってきて置く. 空き箱がなければ補充を待つ"""
        return sequence("SwapBin", MoveArm(robot, "take_bin"), NavigateTo(robot, "bin_storage"), MoveArm(robot, "put_bin"),
                        WaitFor("spare"), MoveArm(robot, "take_bin"), NavigateTo(robot, bin), MoveArm(robot, "put_bin"),
                        MoveArm(robot, "place"), assign(count, 0))

    def place(bin: str, count: str, capacity: int) -> py_trees.behaviour.Behaviour:
        """箱へ運んで入れる. 満杯なら取り替えてから入れる. 運んでいる間に落としたらやめる. 入れたら、手を離れたことをセンサで確かめる"""
        return sequence(
            "Place",
            guard("WhileHolding", "holding", lambda blackboard: blackboard.holding, sequence(
                "Carry", parallel("Approach", NavigateTo(robot, bin), MoveArm(robot, "place")),
                selector("IfFull", check(count, capacity, operator.lt), swap_bin(bin, count)))),
            Release(robot),
            Increment(count),
            WaitFor("holding", False))

    def reject() -> py_trees.behaviour.Behaviour:
        """不良品の箱に捨てる. この箱は満杯にならない"""
        return sequence(
            "Reject",
            guard("WhileHolding", "holding", lambda blackboard: blackboard.holding,
                  parallel("Approach", NavigateTo(robot, "reject_bin"), MoveArm(robot, "place"))),
            Release(robot),
            WaitFor("holding", False))

    def unload_and_recharge() -> py_trees.behaviour.Behaviour:
        """ブロックを持っていたら不良品の箱に置いてから、充電場所へ行って充電する"""
        return sequence(
            "Recharge",
            selector("IfHolding", check("holding", False), sequence("Unload", NavigateTo(robot, "reject_bin"), Release(robot))),
            parallel("GoToDock", NavigateTo(robot, "dock"), MoveArm(robot, "stow")),
            ChargeBattery(robot, 90))

    def sort() -> py_trees.behaviour.Behaviour:
        """ブロックを1つ受け取り、色を見て箱に入れる"""
        return sequence(
            "Sort",
            # 詰まっていないフィーダーにブロックがあればそこへ（A が先）. なければ A で待つ
            selector("ChooseFeeder",
                     sequence("FeederA", Condition("block_a && !jam_a", ["block_a", "jam_a"],
                                                   lambda blackboard: blackboard.block_a and not blackboard.jam_a),
                              pick("feeder_a", "feeder_a_button", "block_a", "jam_a")),
                     sequence("FeederB", Condition("block_b && !jam_b", ["block_b", "jam_b"],
                                                   lambda blackboard: blackboard.block_b and not blackboard.jam_b),
                              pick("feeder_b", "feeder_b_button", "block_b", "jam_b")),
                     pick("feeder_a", "feeder_a_button", "block_a", "jam_a")),
            identify(),
            # ボーナス色が変わると、審判がボーナス箱を空にする
            selector("IfBonusChanged",
                     Condition("bonus == last_bonus", ["bonus", "last_bonus"],
                               lambda blackboard: blackboard.bonus == blackboard.last_bonus),
                     sequence("ResetBonus", Copy("last_bonus", "bonus"), assign("bonus_count", 0))),
            selector("ChooseBin",
                     sequence("Bonus", Condition("color == bonus && bonus_count < 4", ["color", "bonus", "bonus_count"],
                                                 lambda blackboard: blackboard.color == blackboard.bonus and blackboard.bonus_count < 4),
                              place("bonus_bin", "bonus_count", 4)),
                     selector("SwitchColor",
                              sequence("Red", check("color", "red"), place("red_bin", "red_count", 8)),
                              sequence("Green", check("color", "green"), place("green_bin", "green_count", 8)),
                              sequence("Blue", check("color", "blue"), place("blue_bin", "blue_count", 8)),
                              sequence("Yellow", check("color", "yellow"), place("yellow_bin", "yellow_count", 8)),
                              sequence("Black", check("color", "black"), reject()),
                              # 認識できなかったもの
                              reject())))

    return guard("WhileNoEmergency", "emergency", lambda blackboard: not blackboard.emergency, selector(
        "Sorter",
        # タイムアウト. start へ戻り、解除されるまで待つ. アームは移動中にしまう
        sequence("Timeout", check("timeout", True), parallel("GoToStart", NavigateTo(robot, "start"), MoveArm(robot, "stow")),
                 WaitFor("timeout", False)),
        # 電池が減ったら、90 まで充電する. 入ったら充電し終わるまで続ける
        sequence("LowBattery", check("battery", 30, operator.lt), unload_and_recharge()),
        # タイムアウトになるか電池が減ったら、作業を中断する
        guard("WhileWorking", ["timeout", "battery"],
              lambda blackboard: not blackboard.timeout and is_battery_enough(blackboard), sort())))


def match(robot: Robot) -> py_trees.behaviour.Behaviour:
    def shoot_target() -> list[py_trees.behaviour.Behaviour]:
        return [DetectTarget(robot), Aim(robot), Shoot(robot)]

    autonomous = sequence("Autonomous", NavigateTo(robot, "auto_spot_1"), *shoot_target(), NavigateTo(robot, "auto_ball"),
                          retry(Grasp(robot)), NavigateTo(robot, "auto_spot_2"), *shoot_target(), assign("auto_done", True))
    park = selector("IfNotParked", check("parked", True), sequence("Park", LineTrace(robot, "park"), assign("parked", True)))
    zones = selector("Zones", *(
        sequence(f"Zone{zone}", check(f"ball_{zone}", True), LineTrace(robot, f"zone_{zone}"), retry(Grasp(robot)),
                 assign(f"ball_{zone}", False))
        for zone in range(1, 7)))
    score = sequence("Score", LineTrace(robot, "shooting_spot"), *shoot_target())
    teleop = guard("WhileTeleop", "phase", lambda blackboard: blackboard.phase == "teleop", selector(
        "Teleop",
        guard("WhileBatteryIsEnough", "battery", is_battery_enough,
              selector("Play", sequence("CollectAndScore", zones, score), NavigateTo(robot, "center"))),
        recharge(robot)))

    return guard("WhileNoEmergency", "emergency", lambda blackboard: not blackboard.emergency, selector(
        "SwitchPhase",
        sequence("Setup", check("phase", "setup"), assign("auto_done", False), assign("parked", False)),
        sequence("Auto", check("phase", "auto"), selector("IfNotDone", check("auto_done", True), autonomous)),
        sequence("Endgame", check("phase", "endgame"), park),
        teleop))


SCENARIOS = {"shooter": shooter, "relay": relay, "collector": collector, "sorter": sorter, "match": match}
# ツリーが読み書きする状態の初期値
INITIAL_STATE = {"battery": 100, "target": 0, "color": "", "auto_done": False, "parked": False,
                 "red_count": 0, "green_count": 0, "blue_count": 0, "yellow_count": 0, "bonus_count": 0, "last_bonus": ""}


def run_scenario(rule: str) -> dict[str, float]:
    """src/scenarios/run.hpp と同じ. 毎 tick の前に競技場を進め、10 tick ごとにセンサの値をブラックボードへ書く"""
    robot = Robot(rule)
    py_trees.blackboard.Blackboard.clear()
    # 購読コールバックに当たる. ブラックボードへ書く
    node = py_trees.blackboard.Client(name="ros2_node")
    for key, value in {**INITIAL_STATE, **robot.readings()}.items():
        node.register_key(key=key, access=Access.WRITE)
        node.set(key, value)
    tree = py_trees.trees.BehaviourTree(root=forever(SCENARIOS[rule](robot)))

    def publish() -> None:
        for key, value in robot.readings().items():
            node.set(key, value)

    publish()
    samples = []
    for index in range(2000 + 200000):
        robot.step()
        if index % 10 == 0:
            publish()
        started_at = time.perf_counter_ns()
        tree.tick()
        elapsed = time.perf_counter_ns() - started_at
        if index >= 2000:
            samples.append(elapsed)
    print(f"{rule}: py_trees scored {robot.score}", file=sys.stderr)
    samples.sort()

    def percentile(fraction: float) -> float:
        return samples[min(len(samples) - 1, int(fraction * len(samples)))]

    return {"mean": sum(samples) / len(samples), "p50": percentile(0.5), "p99": percentile(0.99),
            "p99.9": percentile(0.999), "max": samples[-1]}
