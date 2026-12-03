#pragma once
#include "helpers.hpp"

namespace test {

struct Copy : Leaf {
  In<std::string> in;
  Out<std::string> out;

  Copy(Binder& binder) : in(binder.in<std::string>("in")), out(binder.out<std::string>("out")) {}

  Status tick(Context&) override {
    out.set(*in);
    return Status::Success;
  }
};

inline void add_copy(Registry& registry) { registry.add<Copy>("Copy"); }

inline const Attributes& attributes_of(const TreeDefinition& definition, const std::string& name) {
  for (uint32_t index = 0; index < definition.size(); index++) {
    if (definition.names[index] == name && definition.nodes[index].kind == Kind::Leaf) {
      return definition.leaves[definition.nodes[index].leaf].attributes;
    }
  }

  static Attributes none;
  return none;
}

}  // namespace test
