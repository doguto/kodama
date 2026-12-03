#pragma once
#include <cstdint>
#include <memory>
#include <string>
#include <vector>

#include "kodama/node/binder.hpp"
#include "kodama/tree/definition.hpp"

namespace kodama {

// TreeDefinition を前順で構築する:
//   builder.begin(Kind::Sequence); builder.leaf("MoveTo", {{"goal", "{target}"}}); builder.end();
//   auto definition = builder.build();
class TreeBuilder {
 public:
  uint32_t begin(Kind kind, int32_t parameter = 0, int32_t second_parameter = 0, std::string name = {});
  void end();

  uint32_t leaf(std::string type, Attributes attributes = {}, std::string name = {});
  uint32_t leaf(LeafSpecification specification, std::string name = {});

  // 条件の葉 condition が Success のときだけ子を実行する。それ以外は otherwise を返す（子を始めるときだけ評価）
  uint32_t begin_precondition(LeafSpecification condition, Status otherwise, std::string name = {});

  // 葉を持つ制御ノード（Switch の条件、独自デコレータ）
  uint32_t begin_with_leaves(
      Kind kind,
      std::vector<LeafSpecification> specifications,
      int32_t parameter = 0,
      int32_t second_parameter = 0,
      std::string name = {});

  void add_variable(VariableDeclaration declaration) { definition_.variables.push_back(std::move(declaration)); }

  // 呼び出し後のビルダーは空になる
  std::shared_ptr<const TreeDefinition> build();

 private:
  void validate(uint32_t index) const;

  TreeDefinition definition_;

  // end() されていない begin()
  std::vector<uint32_t> open_;
};

}  // namespace kodama
