#pragma once
#include <cstdint>
#include <memory>
#include <string>
#include <vector>

#include "kodama/node/binder.hpp"
#include "kodama/tree/definition.hpp"

namespace kodama {

// TreeDef を前順で構築する:
//   b.begin(Kind::Sequence); b.leaf("MoveTo", {{"goal", "{target}"}}); b.end();
//   auto def = b.build();
class TreeBuilder {
 public:
  uint32_t begin(Kind k, int32_t param = 0, int32_t param2 = 0, std::string name = {});
  void end();
  uint32_t leaf(std::string type, Attrs attrs = {}, std::string name = {});
  uint32_t leaf(LeafSpec spec, std::string name = {});
  // 条件の葉 cond が Success のときだけ子を実行する。それ以外は otherwise を返す（子を始めるときだけ評価）
  uint32_t begin_precondition(LeafSpec cond, Status otherwise, std::string name = {});
  // 葉を持つ制御ノード（Switch の条件、独自デコレータ）
  uint32_t begin_with_leaves(Kind k, std::vector<LeafSpec> specs, int32_t param = 0, int32_t param2 = 0, std::string name = {});
  void add_var(VarDecl v) { def_.vars.push_back(std::move(v)); }
  // 検証・解析して定義を引き渡す。呼び出し後のビルダーは空になる
  std::shared_ptr<const TreeDef> build();

 private:
  void validate(uint32_t i) const;
  TreeDef def_;
  std::vector<uint32_t> open_;  // end() されていない begin()
};

}  // namespace kodama
