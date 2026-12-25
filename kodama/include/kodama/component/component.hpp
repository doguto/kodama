#pragma once
#include <any>
#include <string>
#include <vector>

#include "kodama/blackboard/slot.hpp"
#include "kodama/component/context.hpp"

namespace kodama {

namespace builder {
class ComponentInstantiator;
class NodeGenerator;
}

// In<T> / Out<T> / ReadonlyUse<T> / Use<T> が持ち主に登録する、ポート1つの宣言
struct PortDeclaration {
  // In / Out はポート名、ReadonlyUse / Use はキー名
  std::string name;
  bool output = false;

  // ReadonlyUse / Use。XML の属性ではなく、C++ で決めたキーに結びつける
  bool fixed_key = false;
  const SlotType* type = nullptr;

  // 値があればデフォルト値。無ければ属性が必須
  std::any default_value;

  // ポートのオブジェクトと、そこへスロットを結びつける関数
  void* port = nullptr;
  void (*bind)(void* port, SlotBase* slot) = nullptr;
};

// ユーザーが書いて登録するものと、実行器のノードの共通の基底。
// ポートの宣言は自分では持たず、builder が作っている間だけ立てる受け皿に渡す。
// 宣言を読むのは作った直後だけなので、tick で触るオブジェクトを小さく保てる
class Component {
 public:
  Component();

  // ポートが自分の場所を登録しているので、コピーもムーブもできない
  Component(const Component&) = delete;
  Component& operator=(const Component&) = delete;

  virtual ~Component() = default;

  // In<T> / Out<T> / ReadonlyUse<T> / Use<T> が呼ぶ。builder の外で作られたときは捨てる
  void declare_port(PortDeclaration declaration);

 protected:
  // 作ったあとで builder が設定するので、コンストラクタの中では使えない
  Context& context() const { return *context_; }

 private:
  friend class builder::ComponentInstantiator;
  friend class builder::NodeGenerator;

  Context* context_ = nullptr;
};

// builder が Tree の領域に置いたものを持つ。領域は Tree がまとめて解放するので、デストラクタだけ呼ぶ
struct ComponentDestroyer {
  void operator()(Component* component) const { component->~Component(); }
};

}  // namespace kodama
