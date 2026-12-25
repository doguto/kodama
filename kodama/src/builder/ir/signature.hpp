#pragma once
#include <functional>
#include <map>
#include <string>

#include "kodama/blackboard/slot.hpp"
#include "kodama/core/location.hpp"

namespace kodama::builder::ir {

// ツリーを単体で解析した結果。SubTree の呼び出し側はこれだけを見る
struct Signature {
  struct Key {
    // 検査ツールで、未登録の種別のポートにだけつながるキーは nullptr
    const SlotType* type = nullptr;

    // ポートか既存のスロットで C++ の型まで決まっている。false ならスクリプトの型だけが決まっていて、type はその標準の型
    bool exact = false;

    // ツリーが書き込む。リテラルを渡せない
    bool written = false;

    Location location;
  };

  std::map<std::string, Key, std::less<>> keys;

  // {@key} で根に求めるキー
  std::map<std::string, Key, std::less<>> root_keys;
};

}  // namespace kodama::builder::ir
