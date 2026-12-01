// 生成コード（TREES = prod_trees / dev_trees）が XML を直接読んだ結果と一致すること
#include TREES_HPP

#include "xml_helpers.hpp"

using namespace test;

static bool same(const TreeDef& a, const TreeDef& b) {
  if (a.size() != b.size() || a.names != b.names || a.leaves.size() != b.leaves.size()) return false;
  for (size_t i = 0; i < a.size(); i++) {
    auto &x = a.nodes[i], &y = b.nodes[i];
    if (x.kind != y.kind || x.end != y.end || x.leaf != y.leaf || x.param != y.param || x.param2 != y.param2)
      return false;
  }
  for (size_t i = 0; i < a.leaves.size(); i++)
    if (a.leaves[i].type != b.leaves[i].type || a.leaves[i].attrs != b.leaves[i].attrs) return false;
  return a.max_depth == b.max_depth && a.par_need_s == b.par_need_s && a.par_need_f == b.par_need_f &&
         a.reactive_scratch == b.reactive_scratch && a.parallel_strands == b.parallel_strands &&
         a.strand_count == b.strand_count;
}

int main() {
  auto f = TreeFile::load(KODAMA_TEST_XML);
  CHECK(TREES::main_id() == "Main");
  for (auto& id : f.ids()) CHECK(same(*TREES::get(id), *f.get(id)));
  CHECK_THROWS(TREES::get("Nope"));
  CHECK(TREES::kDevBuild == (std::string_view(TREES::source_path()) != ""));

  Fixture fx;
  add_copy(fx.R);
  auto bb = std::make_shared<Blackboard>();
  bb->set<int>("battery", 1);
  for (auto k : {"target", "home", "gain"}) bb->set<std::string>(k, k);
  auto h = TREES::make(TREES::main_id(), fx.R, bb);
  CHECK(h.tick() == Status::Success);
  CHECK(bb->get<std::string>("tmp") == "home");
  return report();
}
