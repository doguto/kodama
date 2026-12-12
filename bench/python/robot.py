"""ロボコンのシナリオの模擬ロボットと競技場. src/scenarios/robot.{hpp,cpp} と同じ動きをする.

ツリーの葉はアクションクライアント・サービスクライアントとしてこれを呼び、センサの値は購読コールバックの代わりに
readings() から10 tick ごとにツリーへ送る.
"""
from enum import Enum

RULES = ("shooter", "relay", "collector", "sorter", "match")

# 1試合 3分 = 18000 tick（1 tick = 10 ms）
MATCH_TICKS = 18000

# 色分けのフィーダーに届くブロックの色の順番
BLOCK_COLORS = (0, 1, 2, 3, 1, 0, 2, 3)
BINS = ("red_bin", "green_bin", "blue_bin", "yellow_bin")
COLOR_NAMES = ("red", "green", "blue", "yellow")
# 審判が送る試合の局面
PHASE_NAMES = ("setup", "auto", "teleop", "endgame")

DISTANCES = {
    "shooter": {},
    "relay": {"checkpoint1": 20, "checkpoint2": 25, "checkpoint3": 20, "goal": 15, "start": 30},
    "collector": {"zone_a": 12, "zone_b": 16, "zone_c": 20, "zone_d": 24, "goal": 15, "dock": 20},
    "sorter": {"red_bin": 10, "green_bin": 14, "blue_bin": 18, "yellow_bin": 22, "bin_storage": 20, "feeder": 12},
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
        self.items: dict[str, bool] = {}
        self.carried = 0
        self.held_color = 0
        self.next_color = 0
        self.grasp_attempts = 0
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
        return self._navigation.send_goal(self.distances.get(goal, 10))

    def navigation(self, goal: int) -> GoalStatus:
        return self._navigation.status(goal)

    def cancel_navigation(self, goal: int) -> None:
        self._navigation.cancel(goal)

    # 発射機の向き・アームの姿勢
    def aim(self, target: int) -> int:
        self.aiming = target
        return self._arm.send_goal(6)

    def move_arm(self, pose: str) -> int:
        return self._arm.send_goal(5)

    def arm(self, goal: int) -> GoalStatus:
        return self._arm.status(goal)

    def cancel_arm(self, goal: int) -> None:
        self._arm.cancel(goal)

    # サービス
    def grasp(self) -> bool:
        """今いる場所の物をつかむ. 1回おきに滑って失敗する. 物がなければ失敗"""
        self.grasp_attempts += 1
        if self.grasp_attempts % 2 == 1:
            return False
        if not self.items.get(self.position, False):
            return False
        self.items[self.position] = False
        self.carried += 1
        if self.rule == "sorter":
            self.held_color = BLOCK_COLORS[self.next_color % len(BLOCK_COLORS)]
            self.next_color += 1
        return True

    def release(self) -> None:
        if self.carried == 0:
            return
        self.carried -= 1
        # 運ぶ競技は、正しい場所に置いたら得点
        if self.position == (BINS[self.held_color] if self.rule == "sorter" else "goal"):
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
            if not items.get("feeder", False) and t % 50 == 0:
                items["feeder"] = True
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
            return {"emergency": self.emergency, "block": items.get("feeder", False)}
        return {"emergency": self.emergency, "phase": PHASE_NAMES[self.phase], "battery": self.battery,
                **{f"ball_{zone}": items.get(f"zone_{zone}", False) for zone in range(1, 7)}}
