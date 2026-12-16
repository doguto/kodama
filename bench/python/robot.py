"""ロボコンのシナリオの模擬ロボットと競技場. src/scenarios/robot.{hpp,cpp} と同じ動きをする.

ツリーの葉はアクションクライアント・サービスクライアントとしてこれを呼び、センサの値は購読コールバックの代わりに
readings() から10 tick ごとにツリーへ送る.
"""
from enum import Enum

RULES = ("shooter", "relay", "collector", "sorter", "match")

# 1試合 3分 = 18000 tick（1 tick = 10 ms）
MATCH_TICKS = 18000

# 色分けのフィーダーに届くブロックの色の順番（0〜3 は赤・緑・青・黄、4 は黒の不良品）. A・B のどちらで受け取っても次の色
BLOCK_COLORS = (0, 1, 2, 3, 4, 1, 0, 3, 2, 0, 1)
BLACK = 4
# 色の箱（赤・緑・青・黄）とボーナス箱. 入る数は色の箱が8個、ボーナス箱が4個
BINS = ("red_bin", "green_bin", "blue_bin", "yellow_bin", "bonus_bin")
BIN_CAPACITY = (8, 8, 8, 8, 4)
BONUS_BIN = 4
# フィーダー A・B と、横のリセットボタン. ブロックが届く間隔と、詰まる間隔
FEEDERS = ("feeder_a", "feeder_b")
BUTTONS = ("feeder_a_button", "feeder_b_button")
FEED_PERIOD = (50, 80)
JAM_PERIOD = (700, 900)
COLOR_NAMES = ("red", "green", "blue", "yellow", "black", "unknown")
UNKNOWN = 5
# 審判が送る試合の局面
PHASE_NAMES = ("setup", "auto", "teleop", "endgame")

DISTANCES = {
    "shooter": {},
    "relay": {"checkpoint1": 20, "checkpoint2": 25, "checkpoint3": 20, "goal": 15, "start": 30},
    "collector": {"zone_a": 12, "zone_b": 16, "zone_c": 20, "zone_d": 24, "goal": 15, "dock": 20},
    "sorter": {"feeder_a": 12, "feeder_b": 16, "feeder_a_button": 14, "feeder_b_button": 18, "red_bin": 10, "green_bin": 14,
               "blue_bin": 18, "yellow_bin": 22, "bonus_bin": 16, "reject_bin": 8, "bin_storage": 20, "dock": 20, "start": 15},
    "match": {"auto_spot_1": 20, "auto_ball": 15, "auto_spot_2": 15, "zone_1": 10, "zone_2": 14, "zone_3": 18,
              "zone_4": 12, "zone_5": 16, "zone_6": 20, "shooting_spot": 15, "center": 8, "dock": 20, "park": 20},
}


class GoalStatus(Enum):
    RUNNING = 0
    SUCCEEDED = 1
    CANCELED = 2


class ActionServer:
    """ゴールを1つずつ受け付けるアクションサーバー. 新しいゴールは前のゴールを置き換える"""

    def __init__(self):
        self.id = 0
        self.remaining = 0
        self.state = GoalStatus.CANCELED

    def send_goal(self, duration: int) -> int:
        self.remaining = duration
        self.state = GoalStatus.RUNNING
        self.id += 1
        return self.id

    def status(self, goal: int) -> GoalStatus:
        return self.state if goal == self.id else GoalStatus.CANCELED

    def cancel(self, goal: int) -> None:
        if goal == self.id and self.state == GoalStatus.RUNNING:
            self.state = GoalStatus.CANCELED

    def step(self, paused: bool) -> bool:
        """1 tick 進め、今のゴールが終わったら True"""
        if self.state != GoalStatus.RUNNING or paused:
            return False
        self.remaining -= 1
        if self.remaining > 0:
            return False
        self.state = GoalStatus.SUCCEEDED
        return True


class Robot:
    def __init__(self, rule: str):
        self.rule = rule
        self.tick = 0
        self.distances = DISTANCES[rule]
        self._navigation = ActionServer()
        self.destination = ""
        self.position = "start"
        self._arm = ActionServer()
        self.aiming = 0
        self.turret = 0
        self.pose = ""
        self.items: dict[str, bool] = {}
        self.carried = 0
        self.held_color = 0
        self.next_color = 0
        self.grasp_attempts = 0
        # 色分け
        self.jammed = [False, False]  # フィーダー A・B が詰まっている
        self.grasped = 0  # つかんだブロックの数
        self.drop_at = 0  # 運んでいる途中でブロックが落ちる tick. 0 は落ちない
        self.detections = 0  # 色認識を呼んだ回数
        self.bonus = 0  # ボーナス色
        self.spares = 3  # 予備の箱置き場にある空き箱
        self.carrying_spare = False  # 空き箱を運んでいる
        self.filled = [0] * 5  # 箱に入っている数（赤・緑・青・黄・ボーナス）
        self.timeout = False
        self.charging = False
        self.battery = 100
        self.lit = 0
        self.emergency = False
        self.blocked = False
        self.phase = 0
        self.score = 0

    # アクション
    def navigate(self, goal: str) -> int:
        # 走り出したら充電は止まる
        self.charging = False
        self.destination = goal
        # もうそこにいれば、すぐ着く
        if goal == self.position:
            return self._navigation.send_goal(1)
        # フィーダーと横のリセットボタンの間は近い
        if self.rule == "sorter":
            for feeder, button in zip(FEEDERS, BUTTONS):
                if (self.position == feeder and goal == button) or (self.position == button and goal == feeder):
                    return self._navigation.send_goal(3)
        return self._navigation.send_goal(self.distances.get(goal, 10))

    def navigation(self, goal: int) -> GoalStatus:
        return self._navigation.status(goal)

    def cancel_navigation(self, goal: int) -> None:
        self._navigation.cancel(goal)

    # 発射機の向き・アームの姿勢
    def aim(self, target: int) -> int:
        self.aiming = target
        self.pose = ""
        return self._arm.send_goal(6)

    def move_arm(self, pose: str) -> int:
        self.pose = pose
        return self._arm.send_goal(5)

    def arm(self, goal: int) -> GoalStatus:
        return self._arm.status(goal)

    def cancel_arm(self, goal: int) -> None:
        self._arm.cancel(goal)

    def feeder_here(self) -> int:
        """色分けで、今いるフィーダー（0: A、1: B）. フィーダーにいなければ -1"""
        return FEEDERS.index(self.position) if self.position in FEEDERS else -1

    def finish_pose(self) -> None:
        """アームの姿勢合わせが終わったときの、色分けの競技場の変化（ボタンを押す・箱を取り替える）"""
        if self.pose == "press":
            # リセットボタンを押すと詰まりが解ける
            for feeder, button in enumerate(BUTTONS):
                if self.position == button:
                    self.jammed[feeder] = False
        elif self.pose == "take_bin":
            # 置き場の空き箱を持ち上げる. 箱の位置で持ち上げるのは満杯の箱で、置き場に戻すだけ
            if self.position == "bin_storage" and self.spares > 0 and not self.carrying_spare:
                self.spares -= 1
                self.carrying_spare = True
        elif self.pose == "put_bin" and self.carrying_spare:
            # 箱の位置に空き箱を置くと、その箱は空になる
            if self.position in BINS:
                self.filled[BINS.index(self.position)] = 0
                self.carrying_spare = False

    # サービス
    def grasp(self) -> bool:
        """今いる場所の物をつかむ. 1回おきに滑って失敗する. 物がなければ失敗"""
        self.grasp_attempts += 1
        if self.grasp_attempts % 2 == 1:
            return False
        # 詰まっているフィーダーからは取れない
        if self.rule == "sorter":
            feeder = self.feeder_here()
            if feeder >= 0 and self.jammed[feeder]:
                return False
        if not self.items.get(self.position, False):
            return False
        self.items[self.position] = False
        self.carried += 1
        if self.rule == "sorter":
            self.held_color = BLOCK_COLORS[self.next_color % len(BLOCK_COLORS)]
            self.next_color += 1
            # 13個に1個は、運ぶ途中（つかんでから 15 tick 後）で落ちる
            self.grasped += 1
            if self.grasped % 13 == 0:
                self.drop_at = self.tick + 15
        return True

    def release(self) -> None:
        if self.carried == 0:
            return
        self.carried -= 1
        if self.rule != "sorter":
            # 運ぶ競技は、正しい場所に置いたら得点
            if self.position == "goal":
                self.score += 1
            return
        self.drop_at = 0
        # 色の箱には同じ色で1点、ボーナス箱にはボーナス色で2点、不良品の箱には黒で1点. 満杯の箱からはあふれて0点
        if self.position in BINS:
            bin = BINS.index(self.position)
            if self.filled[bin] >= BIN_CAPACITY[bin]:
                return
            self.filled[bin] += 1
            if bin == BONUS_BIN:
                if self.held_color == self.bonus:
                    self.score += 2
            elif bin == self.held_color:
                self.score += 1
            return
        if self.position == "reject_bin" and self.held_color == BLACK:
            self.score += 1

    def shoot(self) -> None:
        if self.carried == 0:
            return
        self.carried -= 1
        if self.turret == self.lit:
            self.score += 1

    def detect_target(self) -> int:
        return self.lit

    def detect_color(self) -> str:
        """色認識サービス. 色分けでは7回に1回 "unknown" を返す"""
        if self.rule == "sorter":
            self.detections += 1
            if self.detections % 7 == 0:
                return COLOR_NAMES[UNKNOWN]
        return COLOR_NAMES[self.held_color]

    def set_charging(self, charging: bool) -> None:
        self.charging = charging

    def step(self) -> None:
        """競技場を 1 tick 進める（審判・相手ロボット・玉の補充・電池）"""
        self.tick += 1
        t = self.tick
        items = self.items

        if self.rule == "shooter":
            self.emergency = 1500 <= t % 3000 < 1550
            self.lit = t // 500 % 3
            # 装填装置が 40 tick ごとに玉を1つ込める
            if self.carried == 0 and t % 40 == 0:
                self.carried = 1
        elif self.rule == "relay":
            self.blocked = t % 230 < 20
            if not items.get("start", False) and t % 100 == 0:
                items["start"] = True
        elif self.rule == "collector":
            for zone in range(4):
                name = "zone_" + "abcd"[zone]
                if not items.get(name, False) and t % (400 + 50 * zone) == 0:
                    items[name] = True
        elif self.rule == "sorter":
            self.emergency = 2500 <= t % 5000 < 2550
            self.timeout = 6000 <= t % 7000 < 6100
            for feeder, name in enumerate(FEEDERS):
                if t % JAM_PERIOD[feeder] == 0:
                    self.jammed[feeder] = True
                # 詰まっている間はブロックが届かない
                if not self.jammed[feeder] and not items.get(name, False) and t % FEED_PERIOD[feeder] == 0:
                    items[name] = True
            # ボーナス色は1000 tick 毎に変わり、そのとき審判がボーナス箱を空にする
            if t % 1000 == 0:
                self.bonus = t // 1000 % 4
                self.filled[BONUS_BIN] = 0
            # 予備の箱は1500 tick 毎に3つまで補充される
            if t % 1500 == 0:
                self.spares = 3
            if self.drop_at != 0 and t == self.drop_at:
                self.carried = 0
                self.drop_at = 0
        else:
            in_match = t % MATCH_TICKS
            if in_match == 0:
                # 試合の始め. 玉を1つ積んでおき、自動フェーズで拾う玉を置く
                self.carried = 1
                items["auto_ball"] = True
            self.phase = 0 if in_match < 200 else 1 if in_match < 1700 else 2 if in_match < 16500 else 3
            self.emergency = 4500 <= t % 9000 < 4600
            self.blocked = t % 310 < 40
            self.lit = t // 500 % 3
            for zone in range(6):
                name = f"zone_{zone + 1}"
                if not items.get(name, False) and t % 400 == 60 * zone:
                    items[name] = True

        # 電池は 10 tick に1減り、充電場所で充電している間は3増える
        if t % 10 == 0:
            self.battery = min(100, max(0, self.battery + (3 if self.charging and self.position == "dock" else -1)))

        # アクションサーバー
        if self._navigation.step(self.blocked):
            self.position = self.destination
        if self._arm.step(False):
            self.turret = self.aiming
            if self.rule == "sorter":
                self.finish_pose()

    def readings(self) -> dict:
        """購読しているトピックの今の値"""
        items = self.items
        if self.rule == "shooter":
            return {"emergency": self.emergency, "loaded": self.carried > 0, "lit": self.lit}
        if self.rule == "relay":
            return {"time_up": self.tick % MATCH_TICKS >= 17000, "baton": items.get("start", False),
                    "green": self.tick // 60 % 2 == 0}
        if self.rule == "collector":
            return {"battery": self.battery, **{f"ball_{zone}": items.get(f"zone_{zone}", False) for zone in "abcd"}}
        if self.rule == "sorter":
            return {"emergency": self.emergency, "timeout": self.timeout, "block_a": items.get("feeder_a", False),
                    "block_b": items.get("feeder_b", False), "jam_a": self.jammed[0], "jam_b": self.jammed[1],
                    "holding": self.carried > 0, "bonus": COLOR_NAMES[self.bonus], "spare": self.spares > 0,
                    "battery": self.battery}
        return {"emergency": self.emergency, "phase": PHASE_NAMES[self.phase], "battery": self.battery,
                **{f"ball_{zone}": items.get(f"zone_{zone}", False) for zone in range(1, 7)}}
