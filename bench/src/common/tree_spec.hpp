#pragma once
#include <string>
#include <utility>
#include <vector>

// シナリオが使う制御ノード。各エンジンはこれを自分の表現に変換する
enum class Control {
  Sequence,
  ReactiveSequence,
  ReactiveFallback,
  Timeout,  // parameter = ミリ秒
};

// 葉ノードのポート割り当て。値は "{key}"（ブラックボード参照）またはリテラル
using Attributes = std::vector<std::pair<std::string, std::string>>;

// 両エンジンに同じ名前で登録する葉ノード:
//   Noop             毎回 Success
//   Running          毎回 Running
//   IsPositive       入力 x > 0 なら Success（kodama では純粋）
//   IsPositiveImpure IsPositive と同じだが、kodama では非純粋
//   ReadInteger          入力 in を読んで Success
