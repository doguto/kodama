#include <string>

#include "xml_helpers.hpp"

using namespace test;

static std::string error_of(const std::string& xml) {
  try {
    TreeFile::parse(xml, "t.xml");
  } catch (const Error& error) {
    return error.what();
  }
  return "";
}
static bool has(const std::string& text, const std::string& part) { return text.find(part) != std::string::npos; }

int main() {
  // 1. 基本: 制御ノード・パラメータ・リーフ属性
  {
    auto file = TreeFile::parse(R"(<kodama><Tree id="A">
      <ReactiveSequence>
        <IsPositive x="{v}"/>
        <Timeout milliseconds="3000"><Repeat cycles="-1"><S name="act"/></Repeat></Timeout>
      </ReactiveSequence></Tree></kodama>)");
    CHECK(file.main_id() == "A");
    auto definition = file.main();
    CHECK(definition->size() == 5);
    CHECK(definition->nodes[0].kind == Kind::ReactiveSequence);
    CHECK(definition->nodes[2].kind == Kind::Timeout && definition->nodes[2].parameter == 3000);
    CHECK(definition->nodes[3].kind == Kind::Repeat && definition->nodes[3].parameter == -1);
    CHECK(definition->names[4] == "act");
    CHECK(attributes_of(*definition, "IsPositive") == Attributes({{"x", "{v}"}}));
  }

  // 2. SubTree 展開とキーの付け替え
  {
    auto file = TreeFile::load(KODAMA_TEST_DIR "/data/robot.xml");
    CHECK(file.ids() == std::vector<std::string>({"Approach", "Main"}));
    auto definition = file.main();
    CHECK(attributes_of(*definition, "Approach/Copy").size() == 2);
    // 1回目: goal は {target}、gain はリテラル、tmp は非公開、@ は根
    std::vector<Attributes> copies;
    for (uint32_t index = 0; index < definition->size(); index++)
      if (definition->nodes[index].kind == Kind::Leaf && definition->leaves[definition->nodes[index].leaf].type == "Copy")
        copies.push_back(definition->leaves[definition->nodes[index].leaf].attributes);
    CHECK(copies.size() == 4);
    CHECK(copies[0] == Attributes({{"in", "{target}"}, {"out", "{Approach#1/tmp}"}}));
    CHECK(copies[1] == Attributes({{"in", "3"}, {"out", "{last_gain}"}}));
    // 2回目: _autoremap で外と共有
    CHECK(copies[2] == Attributes({{"in", "{home}"}, {"out", "{tmp}"}}));
    CHECK(copies[3] == Attributes({{"in", "{gain}"}, {"out", "{last_gain}"}}));
    CHECK(definition->names[1] == "IsPositive");
    CHECK(file.get("Approach")->size() == 5);

    // 実行できる
    Fixture fixture;
    add_copy(fixture.registry);
    auto blackboard = std::make_shared<Blackboard>();
    blackboard->set<int>("battery", 1);
    blackboard->set<std::string>("target", "T");
    blackboard->set<std::string>("home", "H");
    blackboard->set<std::string>("gain", "g");
    Tree tree(definition, fixture.registry, blackboard);
    CHECK(tree.tick() == Status::Success);
    CHECK(blackboard->get<std::string>("Approach#1/tmp") == "T");
    CHECK(blackboard->get<std::string>("tmp") == "H");
    CHECK(blackboard->get<std::string>("last_gain") == "g");
  }

  // 3. ネストした SubTree: 引数は呼び出し側のスコープで解決する
  {
    auto file = TreeFile::parse(R"(<kodama main="M">
      <Tree id="M"><SubTree id="A" p="{x}"/></Tree>
      <Tree id="A"><SubTree id="B" q="{p}"/></Tree>
      <Tree id="B"><Sequence><Copy in="{q}" out="{r}"/></Sequence></Tree></kodama>)");
    auto definition = file.main();
    CHECK(definition->leaves[0].attributes == Attributes({{"in", "{x}"}, {"out", "{A#1/B#1/r}"}}));
    CHECK(definition->names[1] == "A/B/Copy");
  }

  // 4. エラーは位置付き
  CHECK(has(error_of("<kodama><Tree id=\"A\">\n  <Sequence>\n</Tree></kodama>"), "t.xml:3:1: mismatched closing tag"));
  CHECK(has(error_of("<kodama><Tree id=\"A\"><Inverter/></Tree></kodama>"), "t.xml:1:22: <Inverter> must have exactly one child"));
  CHECK(has(error_of("<kodama><Tree id=\"A\"><Sequence/></Tree></kodama>"), "at least one child"));
  CHECK(has(error_of("<kodama><Tree id=\"A\"><Timeout><S/></Timeout></Tree></kodama>"), "requires 'milliseconds'"));
  CHECK(has(error_of("<kodama><Tree id=\"A\"><Timeout milliseconds=\"1s\"><S/></Timeout></Tree></kodama>"), "not an integer"));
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
    auto file = TreeFile::parse("<kodama><!-- c --><Tree id='A'><S v='a&lt;b &amp; &quot;c&quot;'/></Tree></kodama>");
    CHECK(file.main()->leaves[0].attributes == Attributes({{"v", "a<b & \"c\""}}));
  }

  // 6. 未登録のリーフは Tree 生成時にノード名付きで失敗
  {
    Fixture fixture;
    auto definition = TreeFile::parse("<kodama><Tree id='A'><Sequence><Nope name='x'/></Sequence></Tree></kodama>").main();
    bool ok = false;
    try { Tree tree(definition, fixture.registry); } catch (const Error& error) { ok = has(error.what(), "x: unknown node type 'Nope'"); }
    CHECK(ok);
  }
  return report();
}
