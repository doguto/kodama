#include <string>

#include "xml_helpers.hpp"

using namespace test;

static std::string error_of(const std::function<void()>& action) {
  try {
    action();
  } catch (const Error& error) {
    return error.what();
  }

  return "";
}

static bool has(const std::string& text, const std::string& part) {
  if (text.find(part) != std::string::npos) return true;

  std::printf("  got: %s\n", text.c_str());
  return false;
}

static std::string xml(const std::string& body, const std::string& variables = "") {
  return "<Kodama>" + variables + "<Tree id='A'>" + body + "</Tree></Kodama>";
}

static std::shared_ptr<const TreeDefinition> definition(const std::string& body, const std::string& variables = "") {
  return TreeFile::parse(xml(body, variables), "t.xml").main();
}

struct TakeInteger : Leaf {
  In<int> value;

  TakeInteger(Binder& binder) : value(binder.in<int>("x")) {}

  Status tick(Context&) override { return *value > 0 ? Status::Success : Status::Failure; }
};

int main() {
  Fixture fixture;
  add_copy(fixture.registry);
  fixture.registry.add<TakeInteger>("TakeInteger");

  // 演算・優先順位・短絡評価・三項演算子
  {
    auto blackboard = std::make_shared<Blackboard>();
    Tree tree(
        definition("<Script code='a := 1 + 2 * 3; b := (1 + 2) * 3; c := 7 / 2; d := 7 / 2.0; e := 7 % 3; "
                   "f := -a + 10; g := 1 &lt; 2 &amp;&amp; !(2 &lt; 1) || false; h := a == 7 ? 1.5 : 2; "
                   "s := \"x\"; z := 5 / 0; k := 10; k -= 3; k *= 2; m := 1; m += 0.5'/>"),
        fixture.registry,
        blackboard);

    CHECK(tree.tick() == Status::Success);
    CHECK(blackboard->get<int64_t>("a") == 7);
    CHECK(blackboard->get<int64_t>("b") == 9);
    CHECK(blackboard->get<int64_t>("c") == 3);
    CHECK(blackboard->get<double>("d") == 3.5);
    CHECK(blackboard->get<int64_t>("e") == 1);
    CHECK(blackboard->get<int64_t>("f") == 3);
    CHECK(blackboard->get<bool>("g") == true);
    CHECK(blackboard->get<double>("h") == 1.5);  // 枝の型が int と double なので double
    CHECK(blackboard->get<std::string>("s") == "x");
    CHECK(blackboard->get<int64_t>("z") == 0);
    CHECK(blackboard->get<int64_t>("k") == 14);
    CHECK(blackboard->get<double>("m") == 1.5);  // m は int と double の代入から double に推論される
  }

  // 代入からの推論は順序に依らない（後で代入される変数を先に読む）
  {
    auto blackboard = std::make_shared<Blackboard>();
    Tree tree(
        definition("<Sequence><Script code='y := x * 2'/><Script code='x := 0.25'/></Sequence>"),
        fixture.registry,
        blackboard);

    tree.tick();
    tree.tick();
    CHECK(blackboard->get<double>("y") == 0.5);
  }

  // Condition と Precondition
  {
    auto blackboard = std::make_shared<Blackboard>();
    Tree tree(
        definition("<Sequence>"
                   "<Script code='n := 2'/>"
                   "<Fallback>"
                   "  <Precondition if='n == 1'><Script code='r := 10'/></Precondition>"
                   "  <Precondition if='n == 2 &amp;&amp; r == 0'><Script code='r := 20'/></Precondition>"
                   "</Fallback>"
                   "<Condition if='r == 20'/>"
                   "<Precondition if='false' else='SUCCESS'><Script code='r := 99'/></Precondition>"
                   "</Sequence>"),
        fixture.registry,
        blackboard);

    CHECK(tree.tick() == Status::Success);
    CHECK(blackboard->get<int64_t>("r") == 20);
  }

  // Precondition は子が Running の間は評価し直さない
  {
    auto blackboard = std::make_shared<Blackboard>();
    blackboard->set<bool>("go", true);
    Fixture other_fixture;
    Tree tree(
        definition("<Precondition if='go'><S/></Precondition>", "<Variable name='go' type='bool'/>"),
        other_fixture.registry,
        blackboard);
    other_fixture.scripts[0]->behavior = [] { return Status::Running; };
    CHECK(tree.tick() == Status::Running);

    blackboard->set<bool>("go", false);
    CHECK(tree.tick() == Status::Running);

    other_fixture.scripts[0]->behavior = [] { return Status::Success; };
    CHECK(tree.tick() == Status::Success);
    CHECK(tree.tick() == Status::Failure);  // 次に始めるときは評価する
  }

  // Condition は pure: Reactive のガードとして入力が変われば止まり、変わらなければ評価を飛ばす
  {
    auto blackboard = std::make_shared<Blackboard>();
    Fixture other_fixture;
    Tree tree(
        definition(
            "<ReactiveSequence><Condition if='speed &lt; 1.0'/><S/></ReactiveSequence>",
            "<Variable name='speed' type='double' initial_value='0.5'/>"),
        other_fixture.registry,
        blackboard);
    other_fixture.scripts[0]->behavior = [] { return Status::Running; };
    CHECK(tree.tick() == Status::Running);
    CHECK(tree.tick() == Status::Running);

    tree.post([](Blackboard& blackboard) { blackboard.set<double>("speed", 2.0); });
    CHECK(tree.tick() == Status::Failure);
    CHECK(other_fixture.scripts[0]->halts == 1);
  }

  // Script の代入で Reactive のガードに印が付く
  {
    auto blackboard = std::make_shared<Blackboard>();
    Fixture other_fixture;
    Tree tree(
        definition(
            "<Parallel><ReactiveSequence><Condition if='!stop'/><S/></ReactiveSequence>"
            "<Sequence><S/><Script code='stop := true'/></Sequence></Parallel>",
            "<Variable name='stop' type='bool' initial_value='false'/>"),
        other_fixture.registry,
        blackboard);
    other_fixture.scripts[0]->behavior = [] { return Status::Running; };
    other_fixture.scripts[1]->behavior = [] { return Status::Running; };
    CHECK(tree.tick() == Status::Running);

    other_fixture.scripts[1]->behavior = [] { return Status::Success; };
    CHECK(tree.tick() == Status::Running);  // この tick で stop := true
    CHECK(tree.tick() == Status::Failure);
    CHECK(other_fixture.scripts[0]->halts == 1);
  }

  // 葉のポートの型と突き合わせる
  {
    auto blackboard = std::make_shared<Blackboard>();
    Tree tree(
        definition("<Sequence><Script code='x := 3'/><TakeInteger x='{x}'/></Sequence>"),
        fixture.registry,
        blackboard);
    CHECK(tree.tick() == Status::Success);
    CHECK(blackboard->get<int>("x") == 3);  // ポートの int32 スロットをそのまま使う

    CHECK(has(error_of([&] {
                Tree other_tree(definition("<Sequence><Script code='x := 2.5'/><TakeInteger x='{x}'/></Sequence>"), fixture.registry);
              }),
              "t.xml:1:51: cannot assign double to 'x' (int)"));
  }

  // SubTree の引数: キーは付け替え、リテラルは定数になる
  {
    auto blackboard = std::make_shared<Blackboard>();
    auto parsed_definition = TreeFile::parse(R"(<Kodama main="M">
      <Variable name="count" type="int" initial_value="0"/>
      <Tree id="M"><Sequence><SubTree id="Inc" c="{count}" step="2"/><SubTree id="Inc" c="{count}" step="3"/></Sequence></Tree>
      <Tree id="Inc"><Sequence><Script code="tmp := c; c += step"/><Condition if="tmp &gt;= 0"/></Sequence></Tree>
    </Kodama>)", "t.xml").main();

    Tree tree(parsed_definition, fixture.registry, blackboard);
    CHECK(tree.tick() == Status::Success);
    CHECK(blackboard->get<int64_t>("count") == 5);
    CHECK(blackboard->get<int64_t>("Inc#2/tmp") == 2);

    CHECK(has(error_of([] {
                TreeFile::parse(R"(<Kodama main="M"><Tree id="M"><SubTree id="B" c="1"/></Tree>
      <Tree id="B"><Script code="c := 2"/></Tree></Kodama>)", "t.xml");
              }),
              "cannot assign to 'c'"));
  }

  // <Variable>: 初期値、事前に set された値は上書きしない、型の不一致
  {
    auto blackboard = std::make_shared<Blackboard>();
    blackboard->set<int64_t>("ext", 7);
    Tree tree(
        definition(
            "<Script code='y := ext + base'/>",
            "<Variable name='ext' type='int' initial_value='1'/><Variable name='base' type='int' initial_value='100'/>"),
        fixture.registry,
        blackboard);
    tree.tick();
    CHECK(blackboard->get<int64_t>("y") == 107);

    auto second_blackboard = std::make_shared<Blackboard>();
    second_blackboard->set<std::string>("ext", "x");
    CHECK(has(error_of([&] {
                Tree other_tree(
                    definition("<Condition if='ext == 1'/>", "<Variable name='ext' type='int'/>"),
                    fixture.registry,
                    second_blackboard);
              }),
              "declared int but the blackboard key is string"));
  }

  // 読み込み時のエラー（属性の中の位置まで出す）
  auto load_error = [](const std::string& body, const std::string& variables = "") {
    return error_of([&] { TreeFile::parse(xml(body, variables), "t.xml"); });
  };

  CHECK(has(load_error("<Condition if='a == '/>"), "t.xml:1:42: unexpected end of expression"));
  CHECK(has(load_error("<Condition if='a &amp;&amp; @'/>"), "t.xml:1:50: unexpected character '@'"));
  CHECK(has(load_error("<Script code='x := 1 y := 2'/>"), "t.xml:1:43: expected ';'"));
  CHECK(has(load_error("<Sequence><Script code='n := 1'/><Condition if='n == true'/></Sequence>"),
            "t.xml:1:72: cannot compare int with bool"));
  CHECK(has(load_error("<Sequence><Script code='n := 1'/><Condition if='n + 1'/></Sequence>"),
            "condition must be bool, got int"));
  CHECK(has(load_error("<Sequence><Script code='n := 1'/><Script code='n := \"a\"'/></Sequence>"),
            "cannot assign string to 'n' (int)"));
  CHECK(has(load_error("<Script code='f := 1.5 % 2'/>"), "'%' needs int operands"));
  CHECK(has(load_error("<Script code='b := true; b += 1'/>"), "'b' is bool, not a number"));
  CHECK(has(load_error("<Script code='v := 1'/>", "<Variable name='v' type='bool'/>"), "cannot assign int to 'v' (bool)"));
  CHECK(has(load_error("<Script code='x := 1'/>", "<Variable name='x' type='int' initial_value='1.5'/>"),
            "initial_value '1.5' is not a int"));
  CHECK(has(load_error("<Precondition if='true' else='RUNNING'><Script code='x := 1'/></Precondition>"),
            "else must be Success or Failure"));

  // 葉のポート由来かもしれないので、読み込み時は未定義でもエラーにしない
  CHECK(load_error("<Condition if='maybe_port &gt; 0'/>").empty());

  // Tree 生成時: 何も定義しない変数はエラー
  CHECK(has(error_of([&] { Tree other_tree(definition("<Condition if='typo &gt; 0'/>"), fixture.registry); }),
            "t.xml:1:37: nothing defines 'typo'"));

  // 葉のポートが定義していれば通る
  {
    Tree other_tree(definition("<Sequence><TakeInteger x='{v}'/><Condition if='v &gt; 0'/></Sequence>"), fixture.registry);
    CHECK(other_tree.size() == 3);
  }

  return report();
}
