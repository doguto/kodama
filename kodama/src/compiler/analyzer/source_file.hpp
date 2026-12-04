#pragma once
#include <initializer_list>
#include <string>
#include <string_view>
#include <vector>

#include "kodama/core/location.hpp"
#include "xml/xml.hpp"

namespace kodama::analyzer {

// <Tree> の中身。<Variable> の並びと、ただ1つの子ノード
struct TreeParts {
  std::vector<const xml::Element*> variables;
  const xml::Element* body = nullptr;
};

// 解析中の定義ファイル。エラーの場所の表示と、<Tree> の引き当てを受け持つ
class SourceFile {
 public:
  SourceFile(const xml::Element& root, const std::string& file) : root_(root), file_(file) {}

  [[noreturn]] void fail(Location location, const std::string& message) const;
  [[noreturn]] void fail(const xml::Element& element, const std::string& message) const { fail(element.location, message); }

  std::string where(Location location) const;

  // name と keys 以外の属性をエラーにする
  void allow_attributes(const xml::Element& element, std::initializer_list<std::string_view> keys) const;

  const xml::Element& root() const { return root_; }
  const std::string& file() const { return file_; }

  const xml::Element& tree(std::string_view id, const xml::Element& at) const;
  size_t tree_count() const;

  TreeParts parts(const xml::Element& tree) const;

 private:
  const xml::Element& root_;
  const std::string& file_;
};

}  // namespace kodama::analyzer
