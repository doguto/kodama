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
using Attrs = std::vector<std::pair<std::string, std::string>>;

class Binder {
 public:
  Binder(Blackboard& bb, const Attrs& attrs, Leaf* leaf) : bb_(bb), attrs_(attrs), leaf_(leaf) {}

  // "{key}" ならブラックボードのキー、それ以外はリテラルとしてこの場で変換する
  template <typename T>
  In<T> in(std::string_view name, std::optional<T> def = std::nullopt) {
    const std::string* raw = find(name);
    const Slot<T>* s = nullptr;
    if (!raw) {
      if (!def) throw Error("missing input port '" + std::string(name) + "'");
      s = bb_.anonymous<T>(*def);
    } else if (auto key = bb_key(*raw)) {
      s = bb_.slot<T>(*key);
    } else {
      try {
        s = bb_.anonymous<T>(parse_value<T>(*raw));
      } catch (const std::exception& e) {
        throw Error("port '" + std::string(name) + "': " + e.what());
      }
    }
    leaf_->deps.push_back(const_cast<Slot<T>*>(s));
    return In<T>(s);
  }
  template <typename T>
  Out<T> out(std::string_view name) {
    const std::string* raw = find(name);
    if (!raw) throw Error("missing output port '" + std::string(name) + "'");
    auto key = bb_key(*raw);
    if (!key) throw Error("output port '" + std::string(name) + "' must be a {key}");
    return Out<T>(bb_.slot<T>(*key));
  }
  void set_pure(bool p = true) { leaf_->pure = p; }
  bool has(std::string_view name) const { return find(name) != nullptr; }  // 省略できるポート用
  const std::string* attr(std::string_view name) const { return find(name); }  // 属性の生の値（"{key}" かリテラル）

 private:
  const std::string* find(std::string_view name) const {
    for (auto& [k, v] : attrs_)
      if (k == name) return &v;
    return nullptr;
  }
  static std::optional<std::string> bb_key(const std::string& v) {
    if (v.size() >= 2 && v.front() == '{' && v.back() == '}') return v.substr(1, v.size() - 2);
    return std::nullopt;
  }
  Blackboard& bb_;
  const Attrs& attrs_;
  Leaf* leaf_;
};

}  // namespace kodama
