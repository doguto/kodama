#pragma once
#include <any>
#include <string>
#include <vector>

#include "kodama/blackboard/slot.hpp"
#include "kodama/core/status.hpp"
#include "kodama/node/context.hpp"

namespace kodama {

// In<T> / Out<T> が持ち主の葉に登録する、ポート1つの宣言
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

class Leaf {
 public:
  Leaf() = default;

  // ポートが自分の場所を登録しているので、コピーもムーブもできない
  Leaf(const Leaf&) = delete;
  Leaf& operator=(const Leaf&) = delete;

  virtual ~Leaf() = default;

  // Running でない状態から入ったとき、tick の前に1回呼ばれる。pure なリーフには呼ばれない
  virtual void start(Context&) {}

  virtual Status tick(Context& context) = 0;

  // Running 中に外から中断されたときだけ呼ばれる
  virtual void halt() {}

  // 結果が入力ポートだけで決まる（副作用も内部状態もない）なら true。入力のバージョンでメモ化される
  bool pure = false;

  // 入力スロット。ツリーの生成時に設定される
  std::vector<SlotBase*> dependencies;

  const std::vector<PortDeclaration>& ports() const { return ports_; }

  void declare_port(PortDeclaration declaration) { ports_.push_back(std::move(declaration)); }

 private:
  std::vector<PortDeclaration> ports_;
};

}  // namespace kodama
