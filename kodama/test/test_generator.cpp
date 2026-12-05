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
        "<ReactiveSequence>"                                              // 0
        "<IsPositive x='1'/>"                                             // 1
        "<Sequence><S/>"                                                  // 2, 3
        "<Timeout milliseconds='3000'><S/></Timeout>"                   // 4, 5
        "</Sequence></ReactiveSequence>");
    const TreeDefinition& definition = tree->definition();

    CHECK(definition.size() == 6);
    CHECK(definition.nodes[0].end == 6 && definition.nodes[1].end == 2);
    CHECK(definition.nodes[2].end == 6 && definition.nodes[4].end == 6);
    CHECK(definition.next_sibling(1) == 2);
    CHECK(definition.child_count(0) == 2 && definition.child_count(2) == 2);
    CHECK(definition.names[0] == "ReactiveSequence" && definition.names[2] == "Sequence" && definition.names[3] == "S");
    CHECK(definition.leaf_count == 3 && definition.nodes[5].leaf == 2);
    CHECK(definition.nodes[4].parameter == 3000);

    CHECK(definition.max_depth == 4);
    CHECK(definition.strand_count == 2);  // メイン + reactive の作業用
    CHECK(definition.reactive_scratch[0] == 1);
  }

  // Parallel の閾値と strand の配置
  {
    auto tree = fixture.build(
        "<Sequence>"
        "<Parallel success_count='-1' failure_count='1'><S/><S/><S/></Parallel>"  // 全成功で成功 / 1つ失敗で失敗
        "<Parallel success_count='2' failure_count='-1'><S/><S/><S/></Parallel>"  // 2つ成功で成功 / 2つ失敗で成功に届かず失敗
        "</Sequence>");
    const TreeDefinition& definition = tree->definition();

    CHECK(definition.parallel_success_threshold[1] == 3 && definition.parallel_failure_threshold[1] == 1);
    CHECK(definition.parallel_success_threshold[5] == 2 && definition.parallel_failure_threshold[5] == 2);
    CHECK(definition.parallel_strands[1] == 1 && definition.parallel_strands[5] == 4);
    CHECK(definition.strand_count == 7);
  }

  // Precondition・Switch・IfElse・独自デコレータは、ノード自身が葉の配列を指す
  {
    auto tree = fixture.build(
        "<Sequence>"
        "<Precondition if='true'><S/></Precondition>"
        "<Switch2 variable='{m}' case_1='1' case_2='2'><S/><S/><S/></Switch2>"
        "</Sequence>",
        nullptr,
        "<Variable name='m' type='int' initial_value='1'/>");
    const TreeDefinition& definition = tree->definition();

    CHECK(definition.nodes[1].kind == Kind::Precondition && definition.nodes[1].leaf == 0);
    CHECK(definition.nodes[2].leaf == 1);
    CHECK(definition.nodes[3].kind == Kind::Switch && definition.nodes[3].leaf == 2);  // case の条件が 2 つ
    CHECK(definition.nodes[4].leaf == 4);
    CHECK(definition.leaf_count == 7);
  }
  {
    auto tree = fixture.build(
        "<IfElse if='m == 1'><S/><S/></IfElse>", nullptr, "<Variable name='m' type='int' initial_value='1'/>");
    const TreeDefinition& definition = tree->definition();

    CHECK(definition.nodes[0].kind == Kind::IfElse && definition.nodes[0].leaf == 0);
    CHECK(definition.nodes[1].leaf == 1 && definition.nodes[2].leaf == 2);
    CHECK(definition.leaf_count == 3);
  }

  CHECK(std::string(kind_name(Kind::KeepRunningUntilFailure)) == "KeepRunningUntilFailure");

  return report();
}
