#include "kodama/tree/analysis.hpp"

#include <algorithm>

namespace kodama {

void analyze(TreeDef& def) {
  const uint32_t N = (uint32_t)def.size();

  // 根からリーフまでの最長チェーンが、どの strand の長さの上限にもなる
  std::vector<uint32_t> depth(N, 1);
  def.max_depth = 0;
  for (uint32_t i = 0; i < N; i++) {
    for (uint32_t c = def.first_child(i); c < def.nodes[i].end; c = def.next_sibling(c)) depth[c] = depth[i] + 1;
    def.max_depth = std::max(def.max_depth, depth[i]);
  }

  // Parallel の閾値と strand の配置: [0] メイン, Reactive* ごとに作業用1本,
  // Parallel の子ごとに1本
  def.par_need_s.assign(N, 0);
  def.par_need_f.assign(N, 0);
  def.reactive_scratch.assign(N, 0);
  def.parallel_strands.assign(N, 0);
  uint32_t strands = 1;
  for (uint32_t i = 0; i < N; i++) {
    const Node& n = def.nodes[i];
    if (is_reactive(n.kind)) def.reactive_scratch[i] = strands++;
    if (n.kind == Kind::Decorator) def.parallel_strands[i] = strands++;
    if (n.kind == Kind::ParallelAll) {
      const int total = (int)def.child_count(i);
      def.par_need_s[i] = total;  // 全部終わるまで待つ
      def.par_need_f[i] = n.param > 0 ? n.param : (n.param < 0 ? total + n.param + 1 : 1);
      def.parallel_strands[i] = strands;
      strands += (uint32_t)total;
    }
    if (n.kind == Kind::Parallel) {
      const int total = (int)def.child_count(i);
      // >0: 絶対値, <0: total + p + 1 (-1 == 全部), 0: 全部 (成功) / 1 (失敗)
      def.par_need_s[i] = n.param > 0 ? n.param : (n.param < 0 ? total + n.param + 1 : total);
      def.par_need_f[i] = n.param2 > 0 ? n.param2 : (n.param2 < 0 ? total + n.param2 + 1 : 1);
      def.parallel_strands[i] = strands;
      strands += (uint32_t)total;
    }
  }
  def.strand_count = strands;
}

}  // namespace kodama
