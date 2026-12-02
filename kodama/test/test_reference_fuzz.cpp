// 独立した素朴な参照実装との差分テスト。ランダムなツリー・リーフの振る舞い・
// ブラックボードの変更に対し、kodama が参照実装とまったく同じイベントログ
// （リーフの tick / halt と各 tick の根のステータス）を出すことを確認する。
#include <kodama/kodama.hpp>
#include <cstdio>
#include <memory>
#include <random>
#include <string>
#include <vector>

using namespace kodama;

// ---------------------------------------------------------------- ツリー記述
struct Desc {
  Kind kind;
  int p1 = 0, p2 = 0;
  int leaf = 0;          // 0 スクリプト, 1 ガード, 2 書き込み
  int id = 0;            // スクリプトの id
  std::string pattern;   // スクリプト用
  int key = 0;           // ガード / 書き込みのブラックボードキー
  std::vector<Desc> kids;
};

struct Gen {
  std::mt19937 rng;
  int leaf_id = 0;
  explicit Gen(uint32_t seed) : rng(seed) {}
  int r(int n) { return (int)(rng() % (uint32_t)n); }
  Desc build(int depth) {
    Desc d;
    int choice = depth <= 0 ? 0 : r(16);
    if (choice < 5) {
      d.kind = Kind::Leaf;
      int k = r(10);
      static const char* pats[] = { "S", "F", "RS", "RRS", "RF", "R", "SRF", "RRRRS", "FS" };
      if (k < 6) { d.leaf = 0; d.id = leaf_id++; d.pattern = pats[r(9)]; }
      else if (k < 9) { d.leaf = 1; d.key = r(4); }
      else { d.leaf = 2; d.key = r(4); }
      return d;
    }
    static const Kind ctl[] = { Kind::Sequence, Kind::SequenceWithMemory, Kind::Fallback, Kind::ReactiveSequence,
                                Kind::ReactiveFallback, Kind::Parallel, Kind::ParallelAll };
    static const Kind dec[] = { Kind::Inverter, Kind::ForceSuccess, Kind::ForceFailure, Kind::Repeat, Kind::Retry,
                                Kind::KeepRunningUntilFailure, Kind::Timeout };
    if (choice < 12) {
      d.kind = ctl[r(7)];
      if (d.kind == Kind::Parallel) { d.p1 = r(3) - 1; d.p2 = r(3); }
      if (d.kind == Kind::ParallelAll) d.p1 = r(3) - 1;
      int n = 1 + r(4);
      for (int i = 0; i < n; i++) d.kids.push_back(build(depth - 1));
    } else {
      d.kind = dec[r(7)];
      if (d.kind == Kind::Repeat || d.kind == Kind::Retry) d.p1 = 1 + r(3);
      if (d.kind == Kind::Timeout) d.p1 = 1000000;  // 発火させず、実行を決定的に保つ
      d.kids.push_back(build(depth - 1));
    }
    return d;
  }
};

static std::string* g_log = nullptr;
static int g_bb[4];  // 参照実装のブラックボード
static int g_writer_v = 0;

static Status scripted(const std::string& pat, int id, int& k) {
  char ch = pat[k++ % pat.size()];
  *g_log += "t" + std::to_string(id) + ch + " ";
  return ch == 'S' ? Status::Success : ch == 'F' ? Status::Failure : Status::Running;
}

// ---------------------------------------------------------------- kodama 側
struct KScripted : Leaf {
  int id; std::string pattern; int k = 0;
  KScripted(Binder&, int id_, std::string p) : id(id_), pattern(std::move(p)) {}
  Status tick(Ctx&) override { return scripted(pattern, id, k); }
  void halt() override { *g_log += "h" + std::to_string(id) + " "; k = 0; }
};
struct KGuard : Leaf {
  In<int> x;
  KGuard(Binder& b) : x(b.in<int>("x")) { b.set_pure(); }
  Status tick(Ctx&) override { return *x > 0 ? Status::Success : Status::Failure; }
};
struct KWriter : Leaf {
  Out<int> out;
  KWriter(Binder& b) : out(b.out<int>("out")) {}
  Status tick(Ctx&) override { out.set((++g_writer_v % 3) - 1); return Status::Success; }
};
static void kbuild(TreeBuilder& t, Registry& reg, const Desc& d) {
  if (d.kind == Kind::Leaf) {
    if (d.leaf == 0) {
      std::string id = "L" + std::to_string(d.id);
      int nid = d.id;
      std::string p = d.pattern;
      reg.add(id, [nid, p](Binder& b) { return std::make_unique<KScripted>(b, nid, p); });
      t.leaf(id);
    } else if (d.leaf == 1) {
      t.leaf("G", { { "x", "{k" + std::to_string(d.key) + "}" } });
    } else {
      t.leaf("W", { { "out", "{k" + std::to_string(d.key) + "}" } });
    }
    return;
  }
  t.begin(d.kind, d.p1, d.p2);
  for (auto& c : d.kids) kbuild(t, reg, c);
  t.end();
}

// ---------------------------------------------------------------- 参照実装（素朴な再帰 BT）
// 教科書的な実装: ノードをポインタでつなぎ、毎 tick 根から辿る。
struct RNode {
  Kind kind;
  int p1 = 0, p2 = 0, leaf = 0, id = 0, key = 0;
  std::string pattern;
  std::vector<std::unique_ptr<RNode>> kids;
  Status status = Status::Idle;
  size_t idx = 0;          // Sequence/Fallback: 再開する子, Reactive: 実行中の子 + 1 (0 = なし)
  int count = 0, k = 0;    // Repeat/Retry の回数, スクリプトのパターン位置
  std::vector<int> done;   // Parallel: 0 実行中 / 未開始, 1 成功, 2 失敗

  static Status cont_of(Kind k) { return (k == Kind::Fallback || k == Kind::ReactiveFallback) ? Status::Failure : Status::Success; }
  static Status stop_of(Kind k) { return cont_of(k) == Status::Success ? Status::Failure : Status::Success; }

  // 実際に halt するのは実行中のノードだけ。終了した SequenceWithMemory は、次回そこから
  // 再開するため失敗した子のインデックスを保持する。
  void halt() {
    if (status == Status::Running) {
      if (kind == Kind::Leaf) {
        if (leaf == 0) { *g_log += "h" + std::to_string(id) + " "; k = 0; }
      } else {
        for (auto& c : kids) c->halt();
      }
      idx = 0;
    }
    if (kind == Kind::Parallel || kind == Kind::ParallelAll) done.assign(kids.size(), 0);
    status = Status::Idle;
  }
  Status tick() {
    bool fresh = status != Status::Running;
    status = run(fresh);
    return status;
  }
  Status run(bool fresh) {
    switch (kind) {
      case Kind::Leaf:
        if (leaf == 0) return scripted(pattern, id, k);
        if (leaf == 1) return g_bb[key] > 0 ? Status::Success : Status::Failure;
        g_bb[key] = (++g_writer_v % 3) - 1;
        return Status::Success;
      case Kind::Sequence: case Kind::SequenceWithMemory: case Kind::Fallback: {
        Status cont = cont_of(kind), stop = stop_of(kind);
        for (size_t c = idx; c < kids.size(); c++) {
          Status s = kids[c]->tick();
          if (s == Status::Running) { idx = c; return s; }
          if (s == stop) { idx = kind == Kind::SequenceWithMemory ? c : 0; return s; }
        }
        idx = 0;
        return cont;
      }
      case Kind::ReactiveSequence: case Kind::ReactiveFallback: {
        Status cont = cont_of(kind), stop = stop_of(kind);
        if (fresh) idx = 0;
        for (size_t c = 0; c < kids.size(); c++) {
          Status s = kids[c]->tick();
          if (s == Status::Running) {
            if (idx && idx - 1 != c) kids[idx - 1]->halt();
            idx = c + 1;
            return s;
          }
          if (idx == c + 1) idx = 0;  // 実行中の子が終了した
          if (s == stop) {
            if (idx) { kids[idx - 1]->halt(); idx = 0; }
            return s;
          }
        }
        return cont;
      }
      case Kind::Parallel: {
        int total = (int)kids.size(), succ = 0, fail = 0;
        if (fresh) done.assign(kids.size(), 0);
        int need_s = p1 > 0 ? p1 : (p1 < 0 ? total + p1 + 1 : total);
        int need_f = p2 > 0 ? p2 : (p2 < 0 ? total + p2 + 1 : 1);
        for (size_t c = 0; c < kids.size(); c++) {
          if (!done[c]) {
            Status s = kids[c]->tick();
            if (s != Status::Running) done[c] = s == Status::Success ? 1 : 2;
          }
          if (done[c] == 1) succ++;
          else if (done[c] == 2) fail++;
          if (succ >= need_s || fail >= need_f) break;  // BT.CPP と同じく残りの子は tick しない
        }
        if (succ >= need_s || fail >= need_f) {
          for (auto& c : kids) c->halt();
          return succ >= need_s ? Status::Success : Status::Failure;
        }
        return Status::Running;
      }
      case Kind::ParallelAll: {
        int total = (int)kids.size(), succ = 0, fail = 0;
        if (fresh) done.assign(kids.size(), 0);
        int need_f = p1 > 0 ? p1 : (p1 < 0 ? total + p1 + 1 : 1);
        for (size_t c = 0; c < kids.size(); c++) {
          if (!done[c]) {
            Status s = kids[c]->tick();
            if (s != Status::Running) done[c] = s == Status::Success ? 1 : 2;
          }
          if (done[c] == 1) succ++;
          else if (done[c] == 2) fail++;
        }
        if (succ + fail < total) return Status::Running;
        return fail >= need_f ? Status::Failure : Status::Success;
      }
      case Kind::Inverter: {
        Status s = kids[0]->tick();
        return s == Status::Running ? s : s == Status::Success ? Status::Failure : Status::Success;
      }
      case Kind::ForceSuccess: { Status s = kids[0]->tick(); return s == Status::Running ? s : Status::Success; }
      case Kind::ForceFailure: { Status s = kids[0]->tick(); return s == Status::Running ? s : Status::Failure; }
      case Kind::KeepRunningUntilFailure: { Status s = kids[0]->tick(); return s == Status::Success ? Status::Running : s; }
      case Kind::Repeat: case Kind::Retry: {
        bool rep = kind == Kind::Repeat;
        if (fresh) count = 0;
        for (;;) {
          Status s = kids[0]->tick();
          if (s == Status::Running) return s;
          if (rep ? s == Status::Failure : s == Status::Success) return s;
          if (p1 >= 0 && ++count >= p1) return rep ? Status::Success : Status::Failure;
        }
      }
      case Kind::Timeout: return kids[0]->tick();  // このテストでは発火しない
      default: return Status::Failure;
    }
  }
};
static std::unique_ptr<RNode> rbuild(const Desc& d) {
  auto n = std::make_unique<RNode>();
  n->kind = d.kind; n->p1 = d.p1; n->p2 = d.p2; n->leaf = d.leaf; n->id = d.id; n->key = d.key; n->pattern = d.pattern;
  for (auto& c : d.kids) n->kids.push_back(rbuild(c));
  return n;
}

// ---------------------------------------------------------------- ドライバ
struct Script { int ticks; std::vector<std::pair<int, int>> writes; int halt_at; };  // tick ごとに (key, val) または (-1, 0)

static Script make_script(uint32_t seed, int ticks) {
  std::mt19937 r(seed * 7 + 1);
  Script s{ ticks, {}, -1 };
  for (int i = 0; i < ticks; i++) {
    if (r() % 3 == 0) s.writes.push_back({ (int)(r() % 4), (int)(r() % 3) - 1 });
    else s.writes.push_back({ -1, 0 });
  }
  if (r() % 2) s.halt_at = ticks / 2;
  return s;
}

static std::string run_kodama(const Desc& d, const Script& sc) {
  std::string log;
  g_log = &log;
  g_writer_v = 0;
  Registry reg;
  reg.add<KGuard>("G");
  reg.add<KWriter>("W");
  auto bb = std::make_shared<Blackboard>();
  for (int i = 0; i < 4; i++) bb->set("k" + std::to_string(i), 1);
  TreeBuilder builder;
  kbuild(builder, reg, d);
  Tree t(builder.build(), reg, bb);
  for (int i = 0; i < sc.ticks; i++) {
    if (sc.writes[i].first >= 0) bb->set("k" + std::to_string(sc.writes[i].first), sc.writes[i].second);
    Status s = t.tick();
    log += "|" + std::to_string((int)s) + "\n";
    if (i == sc.halt_at) { t.halt(); log += "HALT\n"; }
  }
  return log;
}
static std::string run_reference(const Desc& d, const Script& sc) {
  std::string log;
  g_log = &log;
  g_writer_v = 0;
  for (int i = 0; i < 4; i++) g_bb[i] = 1;
  auto root = rbuild(d);
  for (int i = 0; i < sc.ticks; i++) {
    if (sc.writes[i].first >= 0) g_bb[sc.writes[i].first] = sc.writes[i].second;
    Status s = root->tick();
    log += "|" + std::to_string((int)s) + "\n";
    if (i == sc.halt_at) { root->halt(); log += "HALT\n"; }
  }
  return log;
}

int main(int argc, char** argv) {
  int n = argc > 1 ? std::atoi(argv[1]) : 3000;
  int bad = 0;
  for (int seed = 1; seed <= n; seed++) {
    Gen g((uint32_t)seed);
    Desc d = g.build(6);
    Script sc = make_script((uint32_t)seed, 60);
    std::string a = run_reference(d, sc);
    std::string b = run_kodama(d, sc);
    if (a != b) {
      if (bad < 3) {
        size_t i = 0, line = 0, st = 0;
        while (i < a.size() && i < b.size() && a[i] == b[i]) { if (a[i] == '\n') { line++; st = i + 1; } i++; }
        std::printf("seed %d differs at tick %zu\n  reference: %s\n  kodama   : %s\n", seed, line,
                    a.substr(st, a.find('\n', st) - st).c_str(), b.substr(st, b.find('\n', st) - st).c_str());
      }
      bad++;
    }
  }
  std::printf("%d/%d seeds identical to the reference\n", n - bad, n);
  return bad != 0;
}
