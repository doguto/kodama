// Generator が決める木の寸法と、ノードの並び（前順の index）・配置を確かめる
#include "builder/analyzer/analyzer.hpp"
#include "builder/component_registry.hpp"
#include "builder/generator/tree_size.hpp"
#include "builder/parser/xml_parser.hpp"
#include "support/helpers.hpp"

using namespace test;
using namespace kodama::builder;

struct Pass : Decorator {
  NodeResult tick() override { return enter_child(); }
};

int main() {
  ComponentRegistry registry;
  registry.add<Script>("S", ComponentCategory::Action);
  registry.add<IsPositive>("IsPositive", ComponentCategory::Condition);
  registry.add<Pass>("Pass", ComponentCategory::Decorator);

  auto size_of = [&](const std::string& body, const std::string& variables = "") {
    const std::string xml = "<Kodama><Tree id='T'>" + variables + body + "</Tree></Kodama>";
    return measure(*Analyzer(registry, {}, {}).analyze(xml::parse(xml, "t.xml"), "T").root);
  };

  // 最長チェーンは While → Sequence → Timeout → S
  {
    const TreeSize size = size_of(
        "<While if='IsPositive(x: 1)'>"
        "<Sequence><S/>"
        "<Timeout milliseconds='3000'><S/></Timeout>"
        "<Script code='done := true'/>"
        "</Sequence></While>",
        "<Variable name='done' type='bool'/>");

    CHECK(size.node_count == 6);
    CHECK(size.max_depth == 4);
  }

  // If・While・IfElse と、独自デコレータ
  {
    const TreeSize size = size_of(
        "<Sequence>"
        "<If if='m == 1'><S/></If>"
        "<If if='m == 2' else='Failure'><S/></If>"
        "<While if='m == 3' else='Success'><Pass><S/></Pass></While>"
        "<IfElse if='m == 1'><S/><S/></IfElse>"
        "</Sequence>",
        "<Variable name='m' type='int' initial_value='1'/>");

    CHECK(size.node_count == 11);
    CHECK(size.max_depth == 4);
  }

  // 定義ファイルどおりの木で配置を確かめる。最適化は test_optimizer で確かめる
  Fixture::optimization = false;
  Fixture fixture;

  // ノードは Tree の領域にまとめて置くが、登録した型のアラインメントは守る
  {
    struct alignas(64) Aligned : Action {
      Status on_tick() override { return reinterpret_cast<uintptr_t>(this) % 64 == 0 ? Status::Success : Status::Failure; }
    };
    fixture.builder.register_node<Aligned>("Aligned");

    auto tree = fixture.build("<Sequence><S/><Aligned/><S/><Aligned/></Sequence>");
    Status status = Status::Running;
    for (int index = 0; index < 4 && status == Status::Running; index++) status = tree->tick();
    CHECK(status == Status::Success);
  }

  // index は前順。最初の子は親の次、次の兄弟は前の子のサブツリーの次
  {
    Fixture fixture;
    fixture.builder.register_node<Pass>("Pass");

    auto tree = fixture.build(
        "<Sequence>"                                                          // 0
        "<S/>"                                                                // 1
        "<Pass><S/></Pass>"                                                   // 2, 3
        "<IfElse if='IsPositive(x: 0)'><S/><Inverter><S/></Inverter></IfElse>"  // 4, 5, 6, 7
        "<S/>"                                                                // 8
        "</Sequence>");
    CHECK(tree->size() == 9);

    std::vector<std::vector<uint32_t>> paths;
    fixture.scripts[0]->behavior = fixture.scripts[1]->behavior = fixture.scripts[4]->behavior = [&] {
      paths.push_back(tree->running_path());
      return Status::Success;
    };
    fixture.scripts[3]->behavior = [&] {
      paths.push_back(tree->running_path());
      return Status::Failure;
    };

    Status status = Status::Running;
    for (int index = 0; index < 10 && status == Status::Running; index++) status = tree->tick();
    CHECK(status == Status::Success);
    CHECK(paths == std::vector<std::vector<uint32_t>>({{0, 1}, {0, 2, 3}, {0, 4, 6, 7}, {0, 8}}));
  }

  return report();
}
