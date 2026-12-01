#include <string>

#include "xml_helpers.hpp"

using namespace test;

static std::string error_of(const std::string& xml) {
  try {
    TreeFile::parse(xml, "t.xml");
  } catch (const Error& e) {
    return e.what();
  }
  return "";
}
static bool has(const std::string& s, const std::string& sub) { return s.find(sub) != std::string::npos; }

int main() {
  // 1. 基本: 制御ノード・パラメータ・リーフ属性
  {
    auto f = TreeFile::parse(R"(<kodama><Tree id="A">
      <ReactiveSequence>
        <IsPositive x="{v}"/>
        <Timeout msec="3000"><Repeat num_cycles="-1"><S name="act"/></Repeat></Timeout>
      </ReactiveSequence></Tree></kodama>)");
    CHECK(f.main_id() == "A");
    auto d = f.main();
    CHECK(d->size() == 5);
    CHECK(d->nodes[0].kind == Kind::ReactiveSequence);
    CHECK(d->nodes[2].kind == Kind::Timeout && d->nodes[2].param == 3000);
    CHECK(d->nodes[3].kind == Kind::Repeat && d->nodes[3].param == -1);
    CHECK(d->names[4] == "act");
    CHECK(attrs_of(*d, "IsPositive") == Attrs({{"x", "{v}"}}));
  }

  // 2. SubTree 展開とキーの付け替え
  {
    auto f = TreeFile::load(KODAMA_TEST_DIR "/data/robot.xml");
    CHECK(f.ids() == std::vector<std::string>({"Approach", "Main"}));
    auto d = f.main();
    CHECK(attrs_of(*d, "Approach/Copy").size() == 2);
    // 1回目: goal は {target}、gain はリテラル、tmp は非公開、@ は根
    std::vector<Attrs> copies;
    for (uint32_t i = 0; i < d->size(); i++)
      if (d->nodes[i].kind == Kind::Leaf && d->leaves[d->nodes[i].leaf].type == "Copy")
        copies.push_back(d->leaves[d->nodes[i].leaf].attrs);
    CHECK(copies.size() == 4);
    CHECK(copies[0] == Attrs({{"in", "{target}"}, {"out", "{Approach#1/tmp}"}}));
    CHECK(copies[1] == Attrs({{"in", "3"}, {"out", "{last_gain}"}}));
    // 2回目: _autoremap で外と共有
    CHECK(copies[2] == Attrs({{"in", "{home}"}, {"out", "{tmp}"}}));
    CHECK(copies[3] == Attrs({{"in", "{gain}"}, {"out", "{last_gain}"}}));
    CHECK(d->names[1] == "IsPositive");
    CHECK(f.get("Approach")->size() == 5);

    // 実行できる
    Fixture fx;
    add_copy(fx.R);
    auto bb = std::make_shared<Blackboard>();
    bb->set<int>("battery", 1);
    bb->set<std::string>("target", "T");
    bb->set<std::string>("home", "H");
    bb->set<std::string>("gain", "g");
    Tree t(d, fx.R, bb);
    CHECK(t.tick() == Status::Success);
    CHECK(bb->get<std::string>("Approach#1/tmp") == "T");
    CHECK(bb->get<std::string>("tmp") == "H");
    CHECK(bb->get<std::string>("last_gain") == "g");
  }

  // 3. ネストした SubTree: 引数は呼び出し側のスコープで解決する
  {
    auto f = TreeFile::parse(R"(<kodama main="M">
      <Tree id="M"><SubTree id="A" p="{x}"/></Tree>
      <Tree id="A"><SubTree id="B" q="{p}"/></Tree>
      <Tree id="B"><Sequence><Copy in="{q}" out="{r}"/></Sequence></Tree></kodama>)");
    auto d = f.main();
    CHECK(d->leaves[0].attrs == Attrs({{"in", "{x}"}, {"out", "{A#1/B#1/r}"}}));
    CHECK(d->names[1] == "A/B/Copy");
  }

  // 4. エラーは位置付き
  CHECK(has(error_of("<kodama><Tree id=\"A\">\n  <Sequence>\n</Tree></kodama>"), "t.xml:3:1: mismatched closing tag"));
  CHECK(has(error_of("<kodama><Tree id=\"A\"><Inverter/></Tree></kodama>"), "t.xml:1:22: <Inverter> must have exactly one child"));
  CHECK(has(error_of("<kodama><Tree id=\"A\"><Sequence/></Tree></kodama>"), "at least one child"));
  CHECK(has(error_of("<kodama><Tree id=\"A\"><Timeout><S/></Timeout></Tree></kodama>"), "requires 'msec'"));
  CHECK(has(error_of("<kodama><Tree id=\"A\"><Timeout msec=\"1s\"><S/></Timeout></Tree></kodama>"), "not an integer"));
  CHECK(has(error_of("<kodama><Tree id=\"A\"><Sequence foo=\"1\"><S/></Sequence></Tree></kodama>"), "no attribute 'foo'"));
  CHECK(has(error_of("<kodama><Tree id=\"A\"><SubTree id=\"B\"/></Tree></kodama>"), "unknown tree 'B'"));
  CHECK(has(error_of("<kodama main=\"A\"><Tree id=\"A\"><SubTree id=\"B\"/></Tree><Tree id=\"B\"><SubTree id=\"A\"/></Tree></kodama>"), "recursive SubTree"));
  CHECK(has(error_of("<kodama><Tree id=\"A\"><S/></Tree><Tree id=\"B\"><S/></Tree></kodama>"), "requires 'main'"));
  CHECK(has(error_of("<kodama main=\"Z\"><Tree id=\"A\"><S/></Tree></kodama>"), "unknown tree 'Z'"));
  CHECK(has(error_of("<kodama><Tree id=\"A\"><S/></Tree><Tree id=\"A\"><S/></Tree></kodama>"), "duplicate tree 'A'"));
  CHECK(has(error_of("<kodama><Tree id=\"A\"><S/><S/></Tree></kodama>"), "exactly one child"));
  CHECK(has(error_of("<kodama><Tree id=\"A\"><S a=\"1\" a=\"2\"/></Tree></kodama>"), "t.xml:1:31: duplicate attribute"));
  CHECK(has(error_of("<kodama><Tree id=\"A\"><S/></Tree>"), "unclosed element <kodama>"));
  CHECK(has(error_of("<kodama><Tree id=\"A\">hello<S/></Tree></kodama>"), "unexpected text"));
  CHECK(has(error_of("<root/>"), "root element must be <kodama>"));

  // 5. エンティティとコメント
  {
    auto f = TreeFile::parse("<kodama><!-- c --><Tree id='A'><S v='a&lt;b &amp; &quot;c&quot;'/></Tree></kodama>");
    CHECK(f.main()->leaves[0].attrs == Attrs({{"v", "a<b & \"c\""}}));
  }

  // 6. 未登録のリーフは Tree 生成時にノード名付きで失敗
  {
    Fixture fx;
    auto d = TreeFile::parse("<kodama><Tree id='A'><Sequence><Nope name='x'/></Sequence></Tree></kodama>").main();
    bool ok = false;
    try { Tree t(d, fx.R); } catch (const Error& e) { ok = has(e.what(), "x: unknown node type 'Nope'"); }
    CHECK(ok);
  }
  return report();
}
