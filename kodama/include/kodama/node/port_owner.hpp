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

// Action・Condition・Decorator の共通部分
class PortOwner {
 public:
  PortOwner() = default;

  // ポートが自分の場所を登録しているので、コピーもムーブもできない
  PortOwner(const PortOwner&) = delete;
  PortOwner& operator=(const PortOwner&) = delete;

  virtual ~PortOwner() = default;

  const std::vector<PortDeclaration>& ports() const { return ports_; }

  void declare_port(PortDeclaration declaration) { ports_.push_back(std::move(declaration)); }

 private:
  std::vector<PortDeclaration> ports_;
};

}  // namespace kodama
