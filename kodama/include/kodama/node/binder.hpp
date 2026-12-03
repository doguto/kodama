#pragma once
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "kodama/blackboard/blackboard.hpp"
#include "kodama/blackboard/port.hpp"
#include "kodama/core/parse.hpp"
#include "kodama/node/leaf.hpp"

namespace kodama {

// ツリー定義におけるリーフの属性リスト: {ポート名, 値}
using Attributes = std::vector<std::pair<std::string, std::string>>;

class Binder {
 public:
  Binder(Blackboard& blackboard, const Attributes& attributes) : blackboard_(blackboard), attributes_(attributes) {}

  // "{key}" ならブラックボードのキー、それ以外はリテラルとしてこの場で変換する
  template <typename T>
  In<T> in(std::string_view name, std::optional<T> default_value = std::nullopt) {
    const std::string* raw = find(name);
    const Slot<T>* slot = nullptr;

    if (!raw) {
      if (!default_value) throw Error("missing input port '" + std::string(name) + "'");
      slot = blackboard_.anonymous<T>(*default_value);
    } else if (auto key = blackboard_key(*raw)) {
      slot = blackboard_.slot<T>(*key);
    } else {
      try {
        slot = blackboard_.anonymous<T>(parse_value<T>(*raw));
      } catch (const std::exception& error) {
        throw Error("port '" + std::string(name) + "': " + error.what());
      }
    }

    dependencies_.push_back(const_cast<Slot<T>*>(slot));
    return In<T>(slot);
  }

  template <typename T>
  Out<T> out(std::string_view name) {
    const std::string* raw = find(name);
    if (!raw) throw Error("missing output port '" + std::string(name) + "'");

    auto key = blackboard_key(*raw);
    if (!key) throw Error("output port '" + std::string(name) + "' must be a {key}");

    return Out<T>(blackboard_.slot<T>(*key));
  }

  void set_pure(bool pure = true) { pure_ = pure; }

  // 省略できるポート用
  bool has(std::string_view name) const { return find(name) != nullptr; }

  // 属性の生の値（"{key}" かリテラル）
  const std::string* attribute(std::string_view name) const { return find(name); }

  std::vector<SlotBase*> take_dependencies() { return std::move(dependencies_); }
  bool pure() const { return pure_; }

 private:
  const std::string* find(std::string_view name) const {
    for (auto& [attribute_name, value] : attributes_)
      if (attribute_name == name) return &value;
    return nullptr;
  }

  static std::optional<std::string> blackboard_key(const std::string& value) {
    if (value.size() >= 2 && value.front() == '{' && value.back() == '}') return value.substr(1, value.size() - 2);
    return std::nullopt;
  }

  Blackboard& blackboard_;
  const Attributes& attributes_;
  std::vector<SlotBase*> dependencies_;
  bool pure_ = false;
};

}  // namespace kodama
