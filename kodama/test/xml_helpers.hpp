// XML 定義のテスト用リーフ
#pragma once
#include "helpers.hpp"

namespace test {

struct Copy : Leaf {
  In<std::string> in;
  Out<std::string> out;
  Copy(Binder& b) : in(b.in<std::string>("in")), out(b.out<std::string>("out")) {}
  Status tick(Ctx&) override { out.set(*in); return Status::Success; }
};

inline void add_copy(Registry& r) { r.add<Copy>("Copy"); }

inline const Attrs& attrs_of(const TreeDef& d, const std::string& name) {
  for (uint32_t i = 0; i < d.size(); i++)
    if (d.names[i] == name && d.nodes[i].kind == Kind::Leaf) return d.leaves[d.nodes[i].leaf].attrs;
  static Attrs none;
  return none;
}

}  // namespace test
