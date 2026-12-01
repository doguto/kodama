#include <filesystem>
#include <fstream>
#include <thread>

#include "xml_helpers.hpp"

using namespace test;
namespace fs = std::filesystem;

static void write(const fs::path& p, const std::string& s, int bump) {
  std::ofstream(p) << s;
  // mtime の分解能に依存しないよう明示的にずらす
  fs::last_write_time(p, fs::file_time_type::clock::now() + std::chrono::seconds(bump));
}

int main() {
  fs::path p = fs::temp_directory_path() / "kodama_hot_tree_test.xml";
  write(p, "<kodama><Tree id='A'><Copy in='one' out='{o}'/></Tree></kodama>", 0);

  Fixture fx;
  add_copy(fx.R);
  auto bb = std::make_shared<Blackboard>();
  ReloadableTree h(p.string(), fx.R, {.id = "", .watch = true}, bb);
  int reloaded = 0;
  h.set_on_reload([&](Tree&) { reloaded++; });

  CHECK(h.tick() == Status::Success);
  CHECK(bb->get<std::string>("o") == "one");
  CHECK(h.generation() == 0);

  // 更新すると次の確認で作り直す（Blackboard は引き継ぐ）
  write(p, "<kodama><Tree id='A'><Sequence><Copy in='two' out='{o}'/><Copy in='{o}' out='{p}'/></Sequence></Tree></kodama>", 10);
  std::this_thread::sleep_for(std::chrono::milliseconds(250));
  CHECK(h.tick() == Status::Success);
  CHECK(h.generation() == 1 && reloaded == 1);
  CHECK(bb->get<std::string>("p") == "two");
  CHECK(h.tree().size() == 3);

  // 壊れた定義では古いツリーで動き続ける
  write(p, "<kodama><Tree id='A'><Sequence></Tree></kodama>", 20);
  std::this_thread::sleep_for(std::chrono::milliseconds(250));
  CHECK(h.tick() == Status::Success);
  CHECK(h.generation() == 1);
  CHECK(h.last_error().find("mismatched closing tag") != std::string::npos);
  CHECK(h.tree().size() == 3);

  // 未登録ノードも同様
  write(p, "<kodama><Tree id='A'><Nope/></Tree></kodama>", 30);
  std::this_thread::sleep_for(std::chrono::milliseconds(250));
  h.tick();
  CHECK(h.generation() == 1);
  CHECK(h.last_error().find("unknown node type 'Nope'") != std::string::npos);

  // 直せば復帰し、エラーは消える
  write(p, "<kodama><Tree id='A'><Copy in='three' out='{o}'/></Tree></kodama>", 40);
  std::this_thread::sleep_for(std::chrono::milliseconds(250));
  h.tick();
  CHECK(h.generation() == 2 && h.last_error().empty());
  CHECK(bb->get<std::string>("o") == "three");

  // 実行中のノードは切り替え前に halt される
  {
    fs::path q = fs::temp_directory_path() / "kodama_hot_tree_test2.xml";
    write(q, "<kodama><Tree id='A'><S/></Tree></kodama>", 0);
    Fixture g;
    ReloadableTree h2(q.string(), g.R);
    int halts = 0;
    g.S[0]->f = [] { return Status::Running; };
    g.S[0]->h = [&] { halts++; };  // 差し替え後は古い葉が破棄されるので、外で数える
    CHECK(h2.tick() == Status::Running);
    CHECK(h2.reload());
    CHECK(halts == 1);
    CHECK(g.S.size() == 2);
    fs::remove(q);
  }

  // watch = false なら自動では作り直さないが、reload() はできる。id で main 以外も選べる
  {
    ReloadableTree h3(p.string(), fx.R, {.id = "A"});
    write(p, "<kodama><Tree id='A'><Copy in='four' out='{o}'/></Tree></kodama>", 50);
    std::this_thread::sleep_for(std::chrono::milliseconds(250));
    h3.tick();
    CHECK(h3.generation() == 0);
    CHECK(h3.reload() && h3.generation() == 1);
  }
  fs::remove(p);
  return report();
}
