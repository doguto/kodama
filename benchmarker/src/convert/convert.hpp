// BT.CPP v4 のツリーファイル -> kodama の定義ファイル
#pragma once
#include <string>
#include <vector>

#include "model/model.hpp"
#include "scenario/scenario.hpp"

namespace kodama_bench {

struct Converted {
  // 全ツリーを1ファイルに
  std::string kodama_xml;

  // BT.CPP 用にも同じツリー集合を1ファイルに（<include> を展開）
  std::string btcpp_xml;

  // 変換で吸収した差（表示用）
  std::vector<std::string> notes;
};

// files を登録順に読み（<include> も辿る）、1つの kodama 定義にまとめる
Converted convert(const Scenario& scenario, const Model& model);

}  // namespace kodama_bench
