#pragma once
#include <cstdint>
#include <map>
#include <memory>
#include <optional>
#include <string>
#include <type_traits>
#include <typeinfo>
#include <utility>
#include <vector>

#include "kodama/blackboard/slot.hpp"
#include "kodama/core/location.hpp"
#include "kodama/core/status.hpp"
#include "kodama/detail/tree/kind.hpp"
#include "script/ast.hpp"
#include "script/check.hpp"

namespace kodama::builder::ir {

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

// いつも status を返す、副作用のない葉。Optimizer だけが作り、定数はこの形だけで表す
class Constant final : public Node {
 public:
  void accept(Visitor& visitor) override;

  Status status = Status::Success;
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
  virtual void visit(Constant& node) = 0;
  virtual void visit(Decorator& node) = 0;
  virtual void visit(Control& node) = 0;
};

// node が T なら指す。ノードのクラスはどれも final なので、型の比較だけで分かる
template <class T>
T* as(Node& node) {
  static_assert(std::is_final_v<T>);
  return typeid(node) == typeid(T) ? static_cast<T*>(&node) : nullptr;
}

template <class T>
const T* as(const Node& node) {
  return as<T>(const_cast<Node&>(node));
}

inline void Action::accept(Visitor& visitor) { visitor.visit(*this); }
inline void Script::accept(Visitor& visitor) { visitor.visit(*this); }
inline void Constant::accept(Visitor& visitor) { visitor.visit(*this); }
inline void Decorator::accept(Visitor& visitor) { visitor.visit(*this); }
inline void Control::accept(Visitor& visitor) { visitor.visit(*this); }

struct Variable {
  std::string name;
  script::Type type = script::Type::Unknown;
  std::optional<std::string> initial_value;
  Location location;
};

// ツリーを単体で解析した結果。呼び出し側はこれだけを見る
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

struct Tree {
  // SubTree は展開済み
  std::unique_ptr<Node> root;

  // 非公開キーになった呼び出し先の変数を、付け替えた名前で含む
  std::vector<Variable> variables;

  Signature signature;

  // 展開後のすべてのキーの C++ の型
  KeyTypeTable keys;

  // スクリプトが読み書きするキーの型
  script::Environment environment;

  // スロット配置のパスが設定する。まとめて確保するキーの並び
  std::vector<std::pair<std::string, const SlotType*>> slot_layout;
};

struct Module {
  // 空なら入口を決めずに検査だけした
  std::string entry;

  std::map<std::string, Tree, std::less<>> trees;
};

}  // namespace kodama::builder::ir
