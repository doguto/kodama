#pragma once
#include <vector>

#include "xml/xml.hpp"

namespace kodama::analyzer {

// <Tree> の中身。<Variable> の並びと、ただ1つの子ノード
struct TreeParts {
  std::vector<const xml::Element*> variables;
  const xml::Element* body = nullptr;
};

TreeParts tree_parts(const xml::Element& tree);

}  // namespace kodama::analyzer
