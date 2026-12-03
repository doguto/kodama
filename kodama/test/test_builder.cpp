#include "helpers.hpp"

using namespace test;

int main() {
  // 前順レイアウト: 最初の子 = i + 1, 次の兄弟 = end
  {
    TreeBuilder builder;
    builder.begin(Kind::ReactiveSequence, 0, 0, "root");  // 0
    builder.leaf("IsSafe");                                 // 1
    builder.begin(Kind::Sequence);                          // 2
    builder.leaf("Approach");                               // 3
    builder.begin(Kind::Timeout, 3000);                     // 4
    builder.leaf("Grasp");                                  // 5
    builder.end();
    builder.end();
    builder.end();
    auto definition = builder.build();

    CHECK(definition->size() == 6);
    CHECK(definition->nodes[0].end == 6 && definition->nodes[1].end == 2);
    CHECK(definition->nodes[2].end == 6 && definition->nodes[4].end == 6);
    CHECK(definition->next_sibling(1) == 2);
    CHECK(definition->child_count(0) == 2 && definition->child_count(2) == 2);
    CHECK(definition->names[0] == "root" && definition->names[2] == "Sequence" && definition->names[3] == "Approach");
    CHECK(definition->leaves.size() == 3 && definition->leaves[2].type == "Grasp");
    CHECK(definition->nodes[4].parameter == 3000);

    CHECK(definition->max_depth == 4);
    CHECK(definition->strand_count == 2);  // メイン + reactive の作業用
    CHECK(definition->reactive_scratch[0] == 1);
  }

  // Parallel の閾値と strand の配置
  {
    TreeBuilder builder;
    builder.begin(Kind::Sequence);

    builder.begin(Kind::Parallel, -1, 0);  // 全成功で成功 / 1つ失敗で失敗
    builder.leaf("A");
    builder.leaf("B");
    builder.leaf("C");
    builder.end();

    builder.begin(Kind::Parallel, 2, -1);  // 2つ成功で成功 / 全失敗で失敗
    builder.leaf("D");
    builder.leaf("E");
    builder.leaf("F");
    builder.end();

    builder.end();
    auto definition = builder.build();

    CHECK(definition->parallel_success_threshold[1] == 3 && definition->parallel_failure_threshold[1] == 1);
    CHECK(definition->parallel_success_threshold[5] == 2 && definition->parallel_failure_threshold[5] == 3);
    CHECK(definition->parallel_strands[1] == 1 && definition->parallel_strands[5] == 4);
    CHECK(definition->strand_count == 7);
  }

  // 検証
  {
    // 子のないデコレータ
    CHECK_THROWS({
      TreeBuilder builder;
      builder.begin(Kind::Inverter);
      builder.end();
    });

    // 子が2つのデコレータ
    CHECK_THROWS({
      TreeBuilder builder;
      builder.begin(Kind::Inverter);
      builder.leaf("A");
      builder.leaf("B");
      builder.end();
    });

    // 子のない制御ノード
    CHECK_THROWS({
      TreeBuilder builder;
      builder.begin(Kind::Sequence);
      builder.end();
    });

    // begin のない end
    CHECK_THROWS({
      TreeBuilder builder;
      builder.end();
    });

    // 閉じていない
    CHECK_THROWS({
      TreeBuilder builder;
      builder.begin(Kind::Sequence);
      builder.leaf("A");
      builder.build();
    });

    // 空
    CHECK_THROWS({
      TreeBuilder builder;
      builder.build();
    });

    // 根が2つ
    CHECK_THROWS({
      TreeBuilder builder;
      builder.leaf("A");
      builder.leaf("B");
      builder.build();
    });

    // リーフは leaf() を使う
    CHECK_THROWS({
      TreeBuilder builder;
      builder.begin(Kind::Leaf);
    });
  }

  // build() は定義を引き渡し、ビルダーをリセットする
  {
    TreeBuilder builder;
    builder.leaf("A");
    auto first_definition = builder.build();

    builder.leaf("B");
    auto second_definition = builder.build();

    CHECK(first_definition->leaves[0].type == "A");
    CHECK(second_definition->leaves[0].type == "B" && second_definition->size() == 1);
  }

  CHECK(std::string(kind_name(Kind::KeepRunningUntilFailure)) == "KeepRunningUntilFailure");

  return report();
}
