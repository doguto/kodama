#pragma once
#include <array>
#include <cstdint>
#include <string>
#include <unordered_map>
#include <vector>

// ロボコンのシナリオで、ROS 2 側（Nav2・アーム・発射機のアクションサーバー、サービス、センサのトピック、審判の合図）の
// 代わりをする模擬ロボットと競技場. ツリーの葉はアクションクライアント・サービスクライアントとしてこれを呼び、
// センサの値は購読コールバックの代わりに readings() から10 tick ごとにツリーへ送る. どのライブラリも同じものを使う
namespace scenario {

enum class GoalStatus : uint8_t { Running, Succeeded, Canceled };

// ゴールを1つずつ受け付けるアクションサーバー. 新しいゴールは前のゴールを置き換える
class ActionServer {
 public:
  uint64_t send_goal(int64_t duration) {
    remaining_ = duration;
    status_ = GoalStatus::Running;
    return ++id_;
  }
  GoalStatus status(uint64_t id) const { return id == id_ ? status_ : GoalStatus::Canceled; }
  void cancel(uint64_t id) {
    if (id == id_ && status_ == GoalStatus::Running) status_ = GoalStatus::Canceled;
  }

  // 1 tick 進め、今のゴールが終わったら true
  bool step(bool paused) {
    if (status_ != GoalStatus::Running || paused || --remaining_ > 0) return false;
    status_ = GoalStatus::Succeeded;
    return true;
  }

 private:
  uint64_t id_ = 0;
  int64_t remaining_ = 0;
  GoalStatus status_ = GoalStatus::Canceled;
};

// トピックから届く値. ツリーの変数名と値. text があれば文字列（審判の局面など）
struct Reading {
  const char* key;
  bool is_bool;
  int64_t value;
  const char* text = nullptr;
};

enum class Rule { Shooter, Relay, Collector, Sorter, Match };

inline const std::array<const char*, 5> rule_names = { "shooter", "relay", "collector", "sorter", "match" };

class Robot {
 public:
  explicit Robot(Rule rule);

  // 移動（Nav2 の NavigateToPose・ライントレースの代わり）. 障害物や相手ロボットがいる間は進まない
  uint64_t navigate(const std::string& goal);
  GoalStatus navigation(uint64_t id) const { return navigation_.status(id); }
  void cancel_navigation(uint64_t id) { navigation_.cancel(id); }

  // 発射機の向き・アームの姿勢
  uint64_t aim(int64_t target);
  uint64_t move_arm(const std::string& pose);
  GoalStatus arm(uint64_t id) const { return arm_.status(id); }
  void cancel_arm(uint64_t id) { arm_.cancel(id); }

  // サービス
  bool grasp();  // 今いる場所の物をつかむ. 1回おきに滑って失敗する. 物がなければ失敗
  void release();
  void shoot();
  int64_t detect_target() const { return lit_; }
  // 色認識サービス. つかんでいるブロックの色の名前（"red" など）. 色分けでは7回に1回 "unknown" を返す
  const std::string& detect_color();
  void set_charging(bool charging) { charging_ = charging; }

  // 競技場を 1 tick 進める（審判・相手ロボット・玉の補充・電池）
  void step();
  // 購読しているトピックの今の値
  const std::vector<Reading>& readings();

  int64_t score() const { return score_; }

 private:
  bool at(const char* place) const { return position_ == place; }
  // 色分けで、今いるフィーダー（0: A、1: B）. フィーダーにいなければ -1
  int feeder_here() const;
  // アームの姿勢合わせが終わったときの、色分けの競技場の変化（ボタンを押す・箱を取り替える）
  void finish_pose();

  Rule rule_;
  uint64_t tick_ = 0;
  std::unordered_map<std::string, int64_t> distances_;

  ActionServer navigation_;
  std::string destination_;
  std::string position_ = "start";
  ActionServer arm_;
  int64_t aiming_ = 0;
  int64_t turret_ = 0;
  std::string pose_;

  // 場所ごとに置いてある物（玉・ブロック・バトン）
  std::unordered_map<std::string, bool> items_;
  int64_t carried_ = 0;
  int64_t held_color_ = 0;
  int64_t next_color_ = 0;
  int64_t grasp_attempts_ = 0;

  // 色分け
  std::array<bool, 2> jammed_{};  // フィーダー A・B が詰まっている
  int64_t grasped_ = 0;           // つかんだブロックの数
  uint64_t drop_at_ = 0;          // 運んでいる途中でブロックが落ちる tick. 0 は落ちない
  int64_t detections_ = 0;        // 色認識を呼んだ回数
  int64_t bonus_ = 0;             // ボーナス色
  int64_t spares_ = 3;            // 予備の箱置き場にある空き箱
  bool carrying_spare_ = false;   // 空き箱を運んでいる
  std::array<int64_t, 5> filled_{};  // 箱に入っている数（赤・緑・青・黄・ボーナス）
  bool timeout_ = false;

  bool charging_ = false;
  int64_t battery_ = 100;
  int64_t lit_ = 0;
  bool emergency_ = false;
  bool blocked_ = false;
  int64_t phase_ = 0;
  int64_t score_ = 0;
  std::vector<Reading> readings_;
};

}  // namespace scenario
