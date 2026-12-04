#pragma once
#include <cstdint>
#include <map>
#include <memory>
#include <optional>
#include <string>
#include <utility>
#include <vector>

#include "kodama/blackboard/slot.hpp"
#include "kodama/core/location.hpp"
#include "kodama/detail/tree/kind.hpp"
#include "script/ast.hpp"
#include "script/check.hpp"

namespace kodama::ir {

struct Argument {
  enum class Form { Key, Literal } form;
  std::string text;
};

using Ports = std::vector<std::pair<std::string, Argument>>;

using KeyTypeTable = std::map<std::string, const SlotType*, std::less<>>;

class Visitor;

class Node {
 public:
  virtual ~Node() = default;
  virtual void accept(Visitor& visitor) = 0;

  std::string name;
  Location location;
};

class Action final : public Node {
 public:
  void accept(Visitor& visitor) override;

  std::string type;
  Ports ports;
};

class Script final : public Node {
 public:
  void accept(Visitor& visitor) override;

  std::shared_ptr<script::Code> code;
};

class Decorator final : public Node {
 public:
  void accept(Visitor& visitor) override;

  Kind kind = Kind::Inverter;
  int32_t parameter = 0;

  // Precondition は条件が偽のときの Status
  int32_t second_parameter = 0;

  // Precondition
  std::shared_ptr<script::Code> condition;

  // 独自デコレータ（Kind::CustomDecorator）
  std::string type;
  Ports ports;

  std::unique_ptr<Node> child;
};

class Control final : public Node {
 public:
  void accept(Visitor& visitor) override;

  Kind kind = Kind::Sequence;
  int32_t parameter = 0;
  int32_t second_parameter = 0;

  // Switch。children は case ごと + default
  std::vector<std::shared_ptr<script::Code>> cases;

  std::vector<std::unique_ptr<Node>> children;
};

class Visitor {
 public:
  virtual ~Visitor() = default;
  virtual void visit(Action& node) = 0;
  virtual void visit(Script& node) = 0;
  virtual void visit(Decorator& node) = 0;
  virtual void visit(Control& node) = 0;
};

inline void Action::accept(Visitor& visitor) { visitor.visit(*this); }
inline void Script::accept(Visitor& visitor) { visitor.visit(*this); }
inline void Decorator::accept(Visitor& visitor) { visitor.visit(*this); }
inline void Control::accept(Visitor& visitor) { visitor.visit(*this); }

struct Variable {
  std::string name;
  script::Type type = script::Type::Unknown;
  std::optional<std::string> initial_value;
  Location location;
};

struct Tree {
  std::unique_ptr<Node> root;
  std::vector<Variable> variables;

  // Analyzer が確定させる。キーごとの C++ の型（入口のツリーだけ）
  KeyTypeTable keys;

  // Analyzer が確定させる。スクリプトが読み書きするキーの型
  script::Environment environment;

  // スロット配置のパスが設定する。まとめて確保するキーの並び
  std::vector<std::pair<std::string, const SlotType*>> slot_layout;
};

struct Module {
  std::string file;
  std::string main;
  std::map<std::string, Tree, std::less<>> trees;
};

}  // namespace kodama::ir
