#include "compiler/analyzer/global_context.hpp"

#include "compiler/analyzer/diagnostics.hpp"

namespace kodama::analyzer {

const xml::Element& GlobalContext::tree(std::string_view id, const xml::Element& at) const {
  auto found = definitions.find(id);
  if (found == definitions.end()) fail(at, "unknown tree '" + std::string(id) + "'");
  return *found->second;
}

}  // namespace kodama::analyzer
