// シナリオ（YAML）
#pragma once
#include <functional>
#include <optional>
#include <string>
#include <utility>
#include <vector>

#include <kodama/core/status.hpp>

namespace kodama_bench {

using KeyValues = std::vector<std::pair<std::string, std::string>>;

// 葉のふるまい。複数のルールに当たったら、先に書いたルールの項目が優先される
struct Behavior {
  enum class Wait : uint8_t { None, Ticks, Duration, Until };
  std::optional<Wait> wait;
  int ticks = 0;
  double milliseconds = 0;
  std::string until;                     // kodama の式。変数は入力ポート名か Blackboard のキー
  std::optional<double> timeout_milliseconds;      // until が成り立たないまま過ぎたら Failure
  std::optional<kodama::Status> then;    // 待ち終わった後の結果（既定 Success）
  // 出力ポートに書く値（書かないポートは既定値）。列なら終わるたびに次の値（最後の値を繰り返す）
  std::vector<std::pair<std::string, std::vector<std::string>>> outputs;
  std::optional<double> cost_microseconds;         // 毎 tick の処理時間の模擬（busy wait）
};

struct Rule {
  std::string match;  // ノード種別名。* が使える
  KeyValues where;           // ポートの属性（生の値）が一致するノードだけ。例: { value: "{kfs_direction}" }
  Behavior behavior;
};

struct Threshold {
  std::string engine;  // 空なら全エンジン
  std::string metric;  // tick_mean / tick_p50 / tick_p90 / tick_p99 / tick_p999 / tick_max / jitter_p99 / coverage
  std::string operation;      // < <= > >=
  double value = 0;    // ns または %
  std::string text;
};

struct Scenario {
  std::string path, directory;
  std::vector<std::string> files;  // BT.CPP のツリーファイル（登録順）
  std::string main, models;
  KeyValues variables;   // 外から入る変数: 名前 -> "型" または "型 = 初期値"
  double rate_hertz = 1000;
  double duration_seconds = 10;
  bool virtual_clock = true;
  std::vector<std::string> engines{"kodama", "btcpp"};
  struct Input {
    double at = 0;  // 秒
    KeyValues set;
  };
  std::vector<Input> inputs;
  std::vector<Rule> rules;
  std::vector<Threshold> thresholds;
  std::vector<std::string> reached;  // 到達しなければならない SubTree / ノード種別
  bool require_trace_match = false;
  // ツリーの書き換え（両エンジンに同じものをかける）
  bool fix_synchronous_repeat = false;  // 葉1つだけを囲む Repeat -1 を KeepRunningUntilFailure に（1 tick が返らなくなるのを避ける）

  static Scenario load(const std::string& path);
  // ルールを合成する。attr はポート名 -> 属性の生の値（無ければ nullptr）
  Behavior behavior_of(const std::string& type, const std::function<const std::string*(const std::string&)>& attribute) const;
};

double parse_duration_milliseconds(const std::string& status, int* ticks = nullptr);  // "300ms" "1.5s" "20us" "3 ticks"

}  // namespace kodama_bench
