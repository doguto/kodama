#pragma once
#include <cstdint>
#include <string>
#include <utility>

#include "kodama/blackboard/slot.hpp"
#include "kodama/component/component.hpp"

namespace kodama {

// Action・Condition・Decorator のメンバとして宣言する。ツリーの生成時にスロットへ結びつけ、tick 中は名前で引かない。
//   In<double> speed{this, "speed", 0.5};
template <typename T>
class In {
 public:
  In(Component* owner, std::string name) { declare(owner, std::move(name), {}); }
  In(Component* owner, std::string name, T default_value) { declare(owner, std::move(name), std::any(std::move(default_value))); }

  In(const In&) = delete;
  In& operator=(const In&) = delete;

  const T& get() const { return slot_->value; }
  const T& operator*() const { return slot_->value; }
  const T* operator->() const { return &slot_->value; }
  uint32_t version() const { return slot_->version; }

 private:
  void declare(Component* owner, std::string name, std::any default_value) {
    owner->declare_port(PortDeclaration{
        .name = std::move(name),
        .output = false,
        .type = &slot_type<T>(),
        .default_value = std::move(default_value),
        .port = this,
        .bind = [](void* port, SlotBase* slot) { static_cast<In*>(port)->slot_ = static_cast<const Slot<T>*>(slot); },
    });
  }

  const Slot<T>* slot_ = nullptr;
};

// 書き先は "{key}" の属性が必須
template <typename T>
class Out {
 public:
  Out(Component* owner, std::string name) {
    owner->declare_port(PortDeclaration{
        .name = std::move(name),
        .output = true,
        .type = &slot_type<T>(),
        .default_value = {},
        .port = this,
        .bind = [](void* port, SlotBase* slot) { static_cast<Out*>(port)->slot_ = static_cast<Slot<T>*>(slot); },
    });
  }

  Out(const Out&) = delete;
  Out& operator=(const Out&) = delete;

  void set(const T& value) {
    slot_->value = value;
    slot_->bump();
  }

  void set(T&& value) {
    slot_->value = std::move(value);
    slot_->bump();
  }

  // 直接編集するとバージョンが上がらないので、編集後に touch() を呼ぶこと
  T& reference() { return slot_->value; }
  void touch() { slot_->bump(); }

 private:
  Slot<T>* slot_ = nullptr;
};

// XML に書かず、C++ で決めたキーを読む。XML に {key} と書いたポートと同じ扱いで、
// SubTree の中ではそのキーをほかの {key} と同じく付け替える。
//   ReadonlyUse<Pose> pose{this, "robot_pose"};
template <typename T>
class ReadonlyUse {
 public:
  ReadonlyUse(Component* owner, std::string key) {
    owner->declare_port(PortDeclaration{
        .name = std::move(key),
        .output = false,
        .fixed_key = true,
        .type = &slot_type<T>(),
        .default_value = {},
        .port = this,
        .bind = [](void* port, SlotBase* slot) { static_cast<ReadonlyUse*>(port)->slot_ = static_cast<const Slot<T>*>(slot); },
    });
  }

  ReadonlyUse(const ReadonlyUse&) = delete;
  ReadonlyUse& operator=(const ReadonlyUse&) = delete;

  const T& get() const { return slot_->value; }
  const T& operator*() const { return slot_->value; }
  const T* operator->() const { return &slot_->value; }
  uint32_t version() const { return slot_->version; }

 private:
  const Slot<T>* slot_ = nullptr;
};

// XML に書かず、C++ で決めたキーを読み書きする。扱いは ReadonlyUse と同じで、解析ではキーを書くものとみなす
//   Use<Pose> pose{this, "robot_pose"};
template <typename T>
class Use {
 public:
  Use(Component* owner, std::string key) {
    owner->declare_port(PortDeclaration{
        .name = std::move(key),
        .output = true,
        .fixed_key = true,
        .type = &slot_type<T>(),
        .default_value = {},
        .port = this,
        .bind = [](void* port, SlotBase* slot) { static_cast<Use*>(port)->slot_ = static_cast<Slot<T>*>(slot); },
    });
  }

  Use(const Use&) = delete;
  Use& operator=(const Use&) = delete;

  const T& get() const { return slot_->value; }
  const T& operator*() const { return slot_->value; }
  const T* operator->() const { return &slot_->value; }
  uint32_t version() const { return slot_->version; }

  void set(const T& value) {
    slot_->value = value;
    slot_->bump();
  }

  void set(T&& value) {
    slot_->value = std::move(value);
    slot_->bump();
  }

  // 直接編集するとバージョンが上がらないので、編集後に touch() を呼ぶこと
  T& reference() { return slot_->value; }
  void touch() { slot_->bump(); }

 private:
  Slot<T>* slot_ = nullptr;
};

}  // namespace kodama
