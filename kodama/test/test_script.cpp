#include <string>

#include "xml_helpers.hpp"

using namespace test;

static std::string error_of(const std::function<void()>& f) {
  try {
    f();
  } catch (const Error& e) {
    return e.what();
  }
  return "";
}
static bool has(const std::string& s, const std::string& sub) {
  if (s.find(sub) != std::string::npos) return true;
  std::printf("  got: %s\n", s.c_str());
  return false;
}
static std::string xml(const std::string& body, const std::string& vars = "") {
  return "<kodama>" + vars + "<Tree id='A'>" + body + "</Tree></kodama>";
}
static std::shared_ptr<const TreeDef> def(const std::string& body, const std::string& vars = "") {
  return TreeFile::parse(xml(body, vars), "t.xml").main();
}

// 整数で受けるポートを持つ葉
struct TakeInt : Leaf {
  In<int> x;
  TakeInt(Binder& b) : x(b.in<int>("x")) {}
  Status tick(Ctx&) override { return *x > 0 ? Status::Success : Status::Failure; }
};

int main() {
  Fixture fx;
  add_copy(fx.R);
  fx.R.add<TakeInt>("TakeInt");

  // 1. 演算・優先順位・短絡評価・三項演算子
  {
    auto bb = std::make_shared<Blackboard>();
    Tree t(def("<Script code='a := 1 + 2 * 3; b := (1 + 2) * 3; c := 7 / 2; d := 7 / 2.0; e := 7 % 3; "
               "f := -a + 10; g := 1 &lt; 2 &amp;&amp; !(2 &lt; 1) || false; h := a == 7 ? 1.5 : 2; "
               "s := \"x\"; z := 5 / 0; k := 10; k -= 3; k *= 2; m := 1; m += 0.5'/>"),
           fx.R, bb);
    CHECK(t.tick() == Status::Success);
    CHECK(bb->get<int64_t>("a") == 7);
    CHECK(bb->get<int64_t>("b") == 9);
    CHECK(bb->get<int64_t>("c") == 3);
    CHECK(bb->get<double>("d") == 3.5);
    CHECK(bb->get<int64_t>("e") == 1);
    CHECK(bb->get<int64_t>("f") == 3);
    CHECK(bb->get<bool>("g") == true);
    CHECK(bb->get<double>("h") == 1.5);  // 枝の型が int と double なので double
    CHECK(bb->get<std::string>("s") == "x");
    CHECK(bb->get<int64_t>("z") == 0);
    CHECK(bb->get<int64_t>("k") == 14);
    CHECK(bb->get<double>("m") == 1.5);  // m は int と double の代入から double に推論される
  }

  // 2. 代入からの推論は順序に依らない（後で代入される変数を先に読む）
  {
    auto bb = std::make_shared<Blackboard>();
    Tree t(def("<Sequence><Script code='y := x * 2'/><Script code='x := 0.25'/></Sequence>"), fx.R, bb);
    t.tick();
    t.tick();
    CHECK(bb->get<double>("y") == 0.5);
  }

  // 3. Condition と Precondition
  {
    auto bb = std::make_shared<Blackboard>();
    Tree t(def("<Sequence>"
               "<Script code='n := 2'/>"
               "<Fallback>"
               "  <Precondition if='n == 1'><Script code='r := 10'/></Precondition>"
               "  <Precondition if='n == 2 &amp;&amp; r == 0'><Script code='r := 20'/></Precondition>"
               "</Fallback>"
               "<Condition if='r == 20'/>"
               "<Precondition if='false' else='SUCCESS'><Script code='r := 99'/></Precondition>"
               "</Sequence>"),
           fx.R, bb);
    CHECK(t.tick() == Status::Success);
    CHECK(bb->get<int64_t>("r") == 20);
  }

  // 4. Precondition は子が Running の間は評価し直さない
  {
    auto bb = std::make_shared<Blackboard>();
    bb->set<bool>("go", true);
    Fixture g;
    Tree t(def("<Precondition if='go'><S/></Precondition>", "<Var name='go' type='bool'/>"), g.R, bb);
    g.S[0]->f = [] { return Status::Running; };
    CHECK(t.tick() == Status::Running);
    bb->set<bool>("go", false);
    CHECK(t.tick() == Status::Running);
    g.S[0]->f = [] { return Status::Success; };
    CHECK(t.tick() == Status::Success);
    CHECK(t.tick() == Status::Failure);  // 次に始めるときは評価する
  }

  // 5. Condition は pure: Reactive のガードとして入力が変われば止まり、変わらなければ評価を飛ばす
  {
    auto bb = std::make_shared<Blackboard>();
    Fixture g;
    Tree t(def("<ReactiveSequence><Condition if='speed &lt; 1.0'/><S/></ReactiveSequence>",
               "<Var name='speed' type='double' init='0.5'/>"),
           g.R, bb);
    g.S[0]->f = [] { return Status::Running; };
    CHECK(t.tick() == Status::Running);
    CHECK(t.tick() == Status::Running);
    t.post([](Blackboard& b) { b.set<double>("speed", 2.0); });
    CHECK(t.tick() == Status::Failure);
    CHECK(g.S[0]->halts == 1);
  }

  // 6. Script の代入で Reactive のガードに印が付く
  {
    auto bb = std::make_shared<Blackboard>();
    Fixture g;
    Tree t(def("<Parallel><ReactiveSequence><Condition if='!stop'/><S/></ReactiveSequence>"
               "<Sequence><S/><Script code='stop := true'/></Sequence></Parallel>",
               "<Var name='stop' type='bool' init='false'/>"),
           g.R, bb);
    g.S[0]->f = [] { return Status::Running; };
    g.S[1]->f = [] { return Status::Running; };
    CHECK(t.tick() == Status::Running);
    g.S[1]->f = [] { return Status::Success; };
    CHECK(t.tick() == Status::Running);  // この tick で stop := true
    CHECK(t.tick() == Status::Failure);
    CHECK(g.S[0]->halts == 1);
  }

  // 7. 葉のポートの型と突き合わせる
  {
    auto bb = std::make_shared<Blackboard>();
    Tree t(def("<Sequence><Script code='x := 3'/><TakeInt x='{x}'/></Sequence>"), fx.R, bb);
    CHECK(t.tick() == Status::Success);
    CHECK(bb->get<int>("x") == 3);  // ポートの int32 スロットをそのまま使う
    CHECK(has(error_of([&] { Tree u(def("<Sequence><Script code='x := 2.5'/><TakeInt x='{x}'/></Sequence>"), fx.R); }),
              "t.xml:1:51: cannot assign double to 'x' (int)"));
  }

  // 8. SubTree の引数: キーは付け替え、リテラルは定数になる
  {
    auto bb = std::make_shared<Blackboard>();
    auto d = TreeFile::parse(R"(<kodama main="M">
      <Var name="count" type="int" init="0"/>
      <Tree id="M"><Sequence><SubTree id="Inc" c="{count}" step="2"/><SubTree id="Inc" c="{count}" step="3"/></Sequence></Tree>
      <Tree id="Inc"><Sequence><Script code="tmp := c; c += step"/><Condition if="tmp &gt;= 0"/></Sequence></Tree>
    </kodama>)", "t.xml").main();
    Tree t(d, fx.R, bb);
    CHECK(t.tick() == Status::Success);
    CHECK(bb->get<int64_t>("count") == 5);
    CHECK(bb->get<int64_t>("Inc#2/tmp") == 2);
    CHECK(has(error_of([] { TreeFile::parse(R"(<kodama main="M"><Tree id="M"><SubTree id="B" c="1"/></Tree>
      <Tree id="B"><Script code="c := 2"/></Tree></kodama>)", "t.xml"); }), "cannot assign to 'c'"));
  }

  // 9. <Var>: 初期値、事前に set された値は上書きしない、型の不一致
  {
    auto bb = std::make_shared<Blackboard>();
    bb->set<int64_t>("ext", 7);
    Tree t(def("<Script code='y := ext + base'/>", "<Var name='ext' type='int' init='1'/><Var name='base' type='int' init='100'/>"),
           fx.R, bb);
    t.tick();
    CHECK(bb->get<int64_t>("y") == 107);
    auto bb2 = std::make_shared<Blackboard>();
    bb2->set<std::string>("ext", "x");
    CHECK(has(error_of([&] { Tree u(def("<Condition if='ext == 1'/>", "<Var name='ext' type='int'/>"), fx.R, bb2); }),
              "declared int but the blackboard key is string"));
  }

  // 10. 読み込み時のエラー（属性の中の位置まで出す）
  auto load_err = [](const std::string& body, const std::string& vars = "") {
    return error_of([&] { TreeFile::parse(xml(body, vars), "t.xml"); });
  };
  CHECK(has(load_err("<Condition if='a == '/>"), "t.xml:1:42: unexpected end of expression"));
  CHECK(has(load_err("<Condition if='a &amp;&amp; @'/>"), "t.xml:1:50: unexpected character '@'"));
  CHECK(has(load_err("<Script code='x := 1 y := 2'/>"), "t.xml:1:43: expected ';'"));
  CHECK(has(load_err("<Sequence><Script code='n := 1'/><Condition if='n == true'/></Sequence>"), "t.xml:1:72: cannot compare int with bool"));
  CHECK(has(load_err("<Sequence><Script code='n := 1'/><Condition if='n + 1'/></Sequence>"), "condition must be bool, got int"));
  CHECK(has(load_err("<Sequence><Script code='n := 1'/><Script code='n := \"a\"'/></Sequence>"), "cannot assign string to 'n' (int)"));
  CHECK(has(load_err("<Script code='f := 1.5 % 2'/>"), "'%' needs int operands"));
  CHECK(has(load_err("<Script code='b := true; b += 1'/>"), "'b' is bool, not a number"));
  CHECK(has(load_err("<Script code='v := 1'/>", "<Var name='v' type='bool'/>"), "cannot assign int to 'v' (bool)"));
  CHECK(has(load_err("<Script code='x := 1'/>", "<Var name='x' type='int' init='1.5'/>"), "init '1.5' is not a int"));
  CHECK(has(load_err("<Precondition if='true' else='RUNNING'><Script code='x := 1'/></Precondition>"), "else must be Success or Failure"));
  // 葉のポート由来かもしれないので、読み込み時は未定義でもエラーにしない
  CHECK(load_err("<Condition if='maybe_port &gt; 0'/>").empty());

  // 11. Tree 生成時: 何も定義しない変数はエラー
  CHECK(has(error_of([&] { Tree u(def("<Condition if='typo &gt; 0'/>"), fx.R); }), "t.xml:1:37: nothing defines 'typo'"));
  {
    // 葉のポートが定義していれば通る
    Tree u(def("<Sequence><TakeInt x='{v}'/><Condition if='v &gt; 0'/></Sequence>"), fx.R);
    CHECK(u.size() == 3);
  }
  return report();
}
