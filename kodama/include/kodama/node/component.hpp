#pragma once
#include <any>
#include <string>
#include <vector>

#include "kodama/blackboard/slot.hpp"

namespace kodama {

// In<T> / Out<T> が持ち主に登録する、ポート1つの宣言
struct PortDeclaration {
  std::string name;
  bool output = false;
  const SlotType* type = nullptr;

  // 値があればデフォルト値。無ければ属性が必須
  std::any default_value;

  // ポートのオブジェクトと、そこへスロットを結びつける関数
  void* port = nullptr;
  void (*bind)(void* port, SlotBase* slot) = nullptr;
};

// ユーザーが書いて登録するものと、実行器のノードの共通の基底。ポートの宣言を持つ
class Component {
 public:
  Component() = default;

  // ポートが自分の場所を登録しているので、コピーもムーブもできない
  Component(const Component&) = delete;
  Component& operator=(const Component&) = delete;

  virtual ~Component() = default;

  const std::vector<PortDeclaration>& ports() const { return ports_; }

  void declare_port(PortDeclaration declaration);

 private:
  std::vector<PortDeclaration> ports_;
};

}  // namespace kodama
