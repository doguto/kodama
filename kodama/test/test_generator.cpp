// Generator が作る平坦化したツリー（前順レイアウトと構造の解析結果）を確かめる
#include "helpers.hpp"

using namespace test;

int main() {
  // 定義ファイルどおりの木で平坦化を確かめる。最適化は test_optimizer で確かめる
  Fixture::optimization = false;

  Fixture fixture;

  // 前順レイアウト: 最初の子 = i + 1, 次の兄弟 = end
  {
    auto tree = fixture.build(
        "<While if='IsPositive(x: 1)'>"                       // 0
        "<Sequence><S/>"                                  // 1, 2
        "<Timeout milliseconds='3000'><S/></Timeout>"       // 3, 4
        "<Script code='done := true'/>"                                   // 5
        "</Sequence></While>",
        nullptr,
        "<Variable name='done' type='bool'/>");
    const TreeDefinition& definition = tree->definition();

    CHECK(definition.size() == 6);
    CHECK(definition.nodes[0].end == 6 && definition.nodes[1].end == 6 && definition.nodes[2].end == 3);
    CHECK(definition.nodes[3].end == 5 && definition.nodes[5].end == 6);
    CHECK(definition.next_sibling(2) == 3 && definition.next_sibling(3) == 5);
    CHECK(definition.child_count(0) == 1 && definition.child_count(1) == 3);
    CHECK(definition.nodes[3].parameter == 3000);

    CHECK(definition.nodes[0].kind == Kind::While && definition.nodes[0].second_parameter == (int32_t)Status::Failure);
    CHECK(definition.nodes[2].kind == Kind::Action && definition.nodes[5].kind == Kind::Script);

    CHECK(definition.max_depth == 4);
  }

  // Parallel の閾値
  {
    auto tree = fixture.build(
        "<Sequence>"
        "<Parallel success_count='-1' failure_count='1'><S/><S/><S/></Parallel>"  // 全成功で成功 / 1つ失敗で失敗
        "<Parallel success_count='2' failure_count='-1'><S/><S/><S/></Parallel>"  // 2つ成功で成功 / 2つ失敗で成功に届かず失敗
        "</Sequence>");
    const TreeDefinition& definition = tree->definition();

    CHECK(definition.parallel_success_threshold[1] == 3 && definition.parallel_failure_threshold[1] == 1);
    CHECK(definition.parallel_success_threshold[5] == 2 && definition.parallel_failure_threshold[5] == 2);
  }

  // If・While の else と、独自デコレータ
  {
    struct Pass : Decorator {
      Status on_tick(Context&, Child& child) override { return child.tick(); }
    };
    fixture.builder.register_node<Pass>("Pass");

    auto tree = fixture.build(
        "<Sequence>"
        "<If if='m == 1'><S/></If>"
        "<If if='m == 2' else='Failure'><S/></If>"
        "<While if='m == 3' else='Success'><Pass><S/></Pass></While>"
        "<IfElse if='m == 1'><S/><S/></IfElse>"
        "</Sequence>",
        nullptr,
        "<Variable name='m' type='int' initial_value='1'/>");
    const TreeDefinition& definition = tree->definition();

    CHECK(definition.nodes[1].kind == Kind::If && definition.nodes[1].second_parameter == (int32_t)Status::Success);
    CHECK(definition.nodes[3].kind == Kind::If && definition.nodes[3].second_parameter == (int32_t)Status::Failure);
    CHECK(definition.nodes[5].kind == Kind::While && definition.nodes[5].second_parameter == (int32_t)Status::Success);
    CHECK(definition.nodes[6].kind == Kind::CustomDecorator);
    CHECK(definition.nodes[8].kind == Kind::IfElse && definition.child_count(8) == 2);
  }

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

  return report();
}
