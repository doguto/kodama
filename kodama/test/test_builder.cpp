// TreeBuilder: レイアウト、検証、ビルド時解析。
#include "helpers.hpp"

using namespace test;

int main() {
  // 前順レイアウト: 最初の子 = i + 1, 次の兄弟 = end
  {
    TreeBuilder b;
    b.begin(Kind::ReactiveSequence, 0, 0, "root");  // 0
    b.leaf("IsSafe");                                 // 1
    b.begin(Kind::Sequence);                          // 2
    b.leaf("Approach");                               // 3
    b.begin(Kind::Timeout, 3000);                     // 4
    b.leaf("Grasp");                                  // 5
    b.end();
    b.end();
    b.end();
    auto def = b.build();
    CHECK(def->size() == 6);
    CHECK(def->nodes[0].end == 6 && def->nodes[1].end == 2 && def->nodes[2].end == 6 && def->nodes[4].end == 6);
    CHECK(def->next_sibling(1) == 2);
    CHECK(def->child_count(0) == 2 && def->child_count(2) == 2);
    CHECK(def->names[0] == "root" && def->names[2] == "Sequence" && def->names[3] == "Approach");
    CHECK(def->leaves.size() == 3 && def->leaves[2].type == "Grasp");
    CHECK(def->nodes[4].param == 3000);
    // 解析
    CHECK(def->max_depth == 4);
    CHECK(def->strand_count == 2);  // メイン + reactive の作業用
    CHECK(def->reactive_scratch[0] == 1);
  }
  // Parallel の閾値と strand の配置
  {
    TreeBuilder b;
    b.begin(Kind::Sequence);
    b.begin(Kind::Parallel, -1, 0);  // 全成功で成功 / 1つ失敗で失敗
    b.leaf("A"); b.leaf("B"); b.leaf("C");
    b.end();
    b.begin(Kind::Parallel, 2, -1);  // 2つ成功で成功 / 全失敗で失敗
    b.leaf("D"); b.leaf("E"); b.leaf("F");
    b.end();
    b.end();
    auto def = b.build();
    CHECK(def->par_need_s[1] == 3 && def->par_need_f[1] == 1);
    CHECK(def->par_need_s[5] == 2 && def->par_need_f[5] == 3);
    CHECK(def->parallel_strands[1] == 1 && def->parallel_strands[5] == 4);
    CHECK(def->strand_count == 7);
  }
  // 検証
  {
    CHECK_THROWS({ TreeBuilder b; b.begin(Kind::Inverter); b.end(); });                           // 子のないデコレータ
    CHECK_THROWS({ TreeBuilder b; b.begin(Kind::Inverter); b.leaf("A"); b.leaf("B"); b.end(); }); // 子が2つ
    CHECK_THROWS({ TreeBuilder b; b.begin(Kind::Sequence); b.end(); });                           // 子のない制御ノード
    CHECK_THROWS({ TreeBuilder b; b.end(); });                                                     // begin のない end
    CHECK_THROWS({ TreeBuilder b; b.begin(Kind::Sequence); b.leaf("A"); b.build(); });            // 閉じていない
    CHECK_THROWS({ TreeBuilder b; b.build(); });                                                   // 空
    CHECK_THROWS({ TreeBuilder b; b.leaf("A"); b.leaf("B"); b.build(); });                        // 根が2つ
    CHECK_THROWS({ TreeBuilder b; b.begin(Kind::Leaf); });                                         // リーフは leaf() を使う
  }
  // build() は定義を引き渡し、ビルダーをリセットする
  {
    TreeBuilder b;
    b.leaf("A");
    auto d1 = b.build();
    b.leaf("B");
    auto d2 = b.build();
    CHECK(d1->leaves[0].type == "A" && d2->leaves[0].type == "B" && d2->size() == 1);
  }
  CHECK(std::string(kind_name(Kind::KeepRunningUntilFailure)) == "KeepRunningUntilFailure");
  return report();
}
