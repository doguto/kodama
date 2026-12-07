// Generator が作る平坦化したツリー（前順の配列と最長チェーン）と、ノードの配置を確かめる
#include "builder/analyzer/analyzer.hpp"
#include "builder/generator/flat_tree.hpp"
#include "helpers.hpp"

using namespace test;

struct Pass : Decorator {
  Status on_tick(Context&, Child& child) override { return child.tick(); }
};

int main() {
  // 定義ファイルどおりの木で平坦化を確かめる。最適化は test_optimizer で確かめる
  NodeCatalog catalog;
  catalog.add<Script>("S", NodeCategory::Action);
  catalog.add<IsPositive>("IsPositive", NodeCategory::Condition);
  catalog.add<Pass>("Pass", NodeCategory::Decorator);

  auto analyze = [&](const std::string& body, const std::string& variables = "") {
    const std::string xml = "<Kodama><Tree id='T'>" + variables + body + "</Tree></Kodama>";
    return Analyzer(catalog, {}, {}).analyze(xml::parse(xml, "t.xml"), "T");
  };

  // 前順レイアウト: 最初の子 = i + 1, 次の兄弟 = end
  {
    auto tree = analyze(
        "<While if='IsPositive(x: 1)'>"                  // 0
        "<Sequence><S/>"                                 // 1, 2
        "<Timeout milliseconds='3000'><S/></Timeout>"    // 3, 4
        "<Script code='done := true'/>"                  // 5
        "</Sequence></While>",
        "<Variable name='done' type='bool'/>");
    const FlatTree flat = flatten(*tree.root);

    CHECK(flat.nodes.size() == 6);
    CHECK(flat.nodes[0].end == 6 && flat.nodes[1].end == 6 && flat.nodes[2].end == 3);
    CHECK(flat.nodes[3].end == 5 && flat.nodes[5].end == 6);
    CHECK(flat.next_sibling(2) == 3 && flat.next_sibling(3) == 5);
    CHECK(flat.child_count(0) == 1 && flat.child_count(1) == 3);

    CHECK(flat.nodes[0].kind == Kind::While && flat.nodes[3].kind == Kind::Timeout);
    CHECK(flat.nodes[2].kind == Kind::Action && flat.nodes[5].kind == Kind::Script);

    // 元になった IR を指す
    CHECK(flat.nodes[0].source == tree.root.get());
    CHECK(ir::as<ir::Decorator>(*flat.nodes[3].source)->parameter == 3000);

    CHECK(flat.max_depth == 4);
  }

  // If・While・IfElse と、独自デコレータ
  {
    auto tree = analyze(
        "<Sequence>"
        "<If if='m == 1'><S/></If>"
        "<If if='m == 2' else='Failure'><S/></If>"
        "<While if='m == 3' else='Success'><Pass><S/></Pass></While>"
        "<IfElse if='m == 1'><S/><S/></IfElse>"
        "</Sequence>",
        "<Variable name='m' type='int' initial_value='1'/>");
    const FlatTree flat = flatten(*tree.root);

    CHECK(flat.nodes[1].kind == Kind::If && flat.nodes[3].kind == Kind::If && flat.nodes[5].kind == Kind::While);
    CHECK(flat.nodes[6].kind == Kind::CustomDecorator);
    CHECK(flat.nodes[8].kind == Kind::IfElse && flat.child_count(8) == 2);
    CHECK(flat.max_depth == 4);
  }

  Fixture::optimization = false;
  Fixture fixture;

  // ノードは Tree の領域にまとめて置くが、登録した型のアラインメントは守る
  {
    struct alignas(64) Aligned : Action {
      Status on_tick(Context&) override { return reinterpret_cast<uintptr_t>(this) % 64 == 0 ? Status::Success : Status::Failure; }
    };
    fixture.builder.register_node<Aligned>("Aligned");

    auto tree = fixture.build("<Sequence><S/><Aligned/><S/><Aligned/></Sequence>");
    Status status = Status::Running;
    for (int index = 0; index < 4 && status == Status::Running; index++) status = tree->tick();
    CHECK(status == Status::Success);
  }

  CHECK(std::string(kind_name(Kind::KeepRunningUntilFailure)) == "KeepRunningUntilFailure");
  CHECK(std::string(kind_name(Kind::While)) == "While");
  CHECK(std::string(kind_name(Kind::Script)) == "Script");
  CHECK(std::string(kind_name(Kind::Constant)) == "Constant");

  return report();
}
