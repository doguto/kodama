// Differential test: random trees, random leaf behaviour, random blackboard
// changes. Every engine must produce exactly the same event log
// (leaf ticks / halts and the root status of every tick).
#include <kodama/kodama.hpp>
#include <cstdio>
#include <random>
#include <string>

using namespace kodama;

struct Log { std::string s; };
static Log* g_log = nullptr;

// Deterministic leaf: on its k-th tick returns pattern[k % len]
struct Scripted : Leaf {
  int id; std::string pattern; int k = 0;
  Scripted(Binder&, int id_, std::string p) : id(id_), pattern(std::move(p)) {}
  Status tick(Ctx&) override {
    char ch = pattern[k++ % pattern.size()];
    g_log->s += "t" + std::to_string(id) + ch + " ";
    return ch == 'S' ? Status::Success : ch == 'F' ? Status::Failure : Status::Running;
  }
  void halt() override { g_log->s += "h" + std::to_string(id) + " "; k = 0; }
};
struct Guard : Leaf {  // pure condition on a blackboard int
  In<int> x; int id;
  Guard(Binder& b, int id_) : x(b.in<int>("x")), id(id_) { b.set_pure(); }
  Status tick(Ctx&) override { return *x > 0 ? Status::Success : Status::Failure; }
};
struct Writer : Leaf {  // impure: writes a key, used to perturb guards mid-tick
  Out<int> out; int v = 0;
  Writer(Binder& b) : out(b.out<int>("out")) {}
  Status tick(Ctx&) override { out.set((++v % 3) - 1); return Status::Success; }
};

struct Gen {
  std::mt19937 rng;
  int leaf_id = 0;
  explicit Gen(uint32_t seed) : rng(seed) {}
  int r(int n) { return (int)(rng() % (uint32_t)n); }
  std::string pattern() {
    static const char* pats[] = { "S", "F", "RS", "RRS", "RF", "R", "SRF", "RRRRS", "FS" };
    return pats[r(9)];
  }
  void build(Tree& t, Registry& reg, int depth) {
    int choice = depth <= 0 ? 0 : r(16);
    if (choice < 5) {  // leaf
      int kind = r(10);
      if (kind < 6) {
        int id = leaf_id++;
        std::string p = pattern();
        reg.add("L" + std::to_string(id), [id, p](Binder& b) { return std::make_unique<Scripted>(b, id, p); });
        t.leaf(reg, "L" + std::to_string(id), {});
      } else if (kind < 9) {
        int id = leaf_id++;
        reg.add("G" + std::to_string(id), [id](Binder& b) { return std::make_unique<Guard>(b, id); });
        t.leaf(reg, "G" + std::to_string(id), { { "x", "{k" + std::to_string(r(4)) + "}" } });
      } else {
        t.leaf(reg, "W", { { "out", "{k" + std::to_string(r(4)) + "}" } });
      }
      return;
    }
    static const Kind ctl[] = { Kind::Sequence, Kind::SequenceWithMemory, Kind::Fallback, Kind::ReactiveSequence,
                                Kind::ReactiveFallback, Kind::Parallel };
    static const Kind dec[] = { Kind::Inverter, Kind::ForceSuccess, Kind::ForceFailure, Kind::Repeat, Kind::Retry,
                                Kind::KeepRunningUntilFailure, Kind::Timeout };
    if (choice < 12) {
      Kind k = ctl[r(6)];
      int p1 = 0, p2 = 0;
      if (k == Kind::Parallel) { p1 = r(3) - 1; p2 = r(3); }
      t.begin(k, p1, p2);
      int n = 1 + r(4);
      for (int i = 0; i < n; i++) build(t, reg, depth - 1);
      t.end();
    } else {
      Kind k = dec[r(7)];
      int p = 0;
      if (k == Kind::Repeat || k == Kind::Retry) p = 1 + r(3);
      if (k == Kind::Timeout) p = 1000000;  // never fires: keep the run deterministic
      t.begin(k, p);
      build(t, reg, depth - 1);
      t.end();
    }
  }
};

static std::string run(uint32_t seed, Engine e, int ticks) {
  Log log;
  g_log = &log;
  Tree::default_engine = e;
  Gen g(seed);
  Registry reg;
  reg.add<Writer>("W");
  Tree t;
  for (int i = 0; i < 4; i++) t.blackboard().set("k" + std::to_string(i), 1);
  g.build(t, reg, 6);
  t.finalize();
  std::mt19937 bbr(seed * 7 + 1);
  for (int i = 0; i < ticks; i++) {
    if (bbr() % 3 == 0) t.blackboard().set("k" + std::to_string(bbr() % 4), (int)(bbr() % 3) - 1);
    Status s = t.tick();
    log.s += "|" + std::to_string((int)s) + "\n";
    if (i == ticks / 2 && bbr() % 2) { t.halt(); log.s += "HALT\n"; }
  }
  return log.s;
}

int main(int argc, char** argv) {
  int n = argc > 1 ? std::atoi(argv[1]) : 3000;
  int bad = 0;
  for (int seed = 1; seed <= n; seed++) {
    std::string a = run(seed, Engine::Recursive, 60);
    std::string b = run(seed, Engine::SuperNode, 60);
    std::string c = run(seed, Engine::Strand, 60);
    std::string h = run(seed, Engine::Hybrid, 60);
    if (a != b || a != c || a != h) {
      if (bad < 3) {
        std::printf("seed %d differs (supernode %s, strand %s, hybrid %s)\n", seed, a == b ? "same" : "DIFF", a == c ? "same" : "DIFF", a == h ? "same" : "DIFF");
        // print first differing line
        auto first_diff = [](const std::string& x, const std::string& y) {
          size_t i = 0, line = 0, start = 0;
          while (i < x.size() && i < y.size() && x[i] == y[i]) { if (x[i] == '\n') { line++; start = i + 1; } i++; }
          return std::make_pair(line, start);
        };
        const std::string& o = a != b ? b : a != c ? c : h;
        auto [ln, st] = first_diff(a, o);
        std::string ref = a.substr(st, a.find('\n', st) - st);
        std::string oth = o.substr(st, o.find('\n', st) - st);
        std::printf("  tick %zu\n  recursive: %s\n  other    : %s\n", ln, ref.c_str(), oth.c_str());
      }
      bad++;
    }
  }
  std::printf("%d/%d seeds identical across engines\n", n - bad, n);
  return bad != 0;
}
