#include <string>

#include "helpers.hpp"

using namespace test;

struct TakeInteger : Action {
  In<int> value{this, "x"};

  Status tick(Context&) override { return *value > 0 ? Status::Success : Status::Failure; }
};

int main() {
  Fixture fixture;
  fixture.builder.register_node<TakeInteger>("TakeInteger");

  // 演算・優先順位・短絡評価・三項演算子
  {
    auto blackboard = std::make_shared<Blackboard>();
    auto tree = fixture.build(
        "<Script code='a := 1 + 2 * 3; b := (1 + 2) * 3; c := 7 / 2; d := 7 / 2.0; e := 7 % 3; "
        "f := -a + 10; g := 1 &lt; 2 &amp;&amp; !(2 &lt; 1) || false; h := a == 7 ? 1.5 : 2; "
        "s := \"x\"; z := 5 / 0; k := 10; k -= 3; k *= 2; m := 1; m += 0.5'/>",
        blackboard);

    CHECK(tree->tick() == Status::Success);
    CHECK(blackboard->get<int64_t>("a") == 7);
    CHECK(blackboard->get<int64_t>("b") == 9);
    CHECK(blackboard->get<int64_t>("c") == 3);
    CHECK(blackboard->get<double>("d") == 3.5);
    CHECK(blackboard->get<int64_t>("e") == 1);
    CHECK(blackboard->get<int64_t>("f") == 3);
    CHECK(blackboard->get<bool>("g") == true);
    CHECK(blackboard->get<double>("h") == 1.5);  // 枝の型が int と float なので float
    CHECK(blackboard->get<std::string>("s") == "x");
    CHECK(blackboard->get<int64_t>("z") == 0);
    CHECK(blackboard->get<int64_t>("k") == 14);
    CHECK(blackboard->get<double>("m") == 1.5);  // m は int と float の代入から float に推論される
  }

  // 代入からの推論は順序に依らない（後で代入される変数を先に読む）
  {
    auto blackboard = std::make_shared<Blackboard>();
    auto tree = fixture.build("<Sequence><Script code='y := x * 2'/><Script code='x := 0.25'/></Sequence>", blackboard);

    tree->tick();
    tree->initialize();
    tree->tick();
    CHECK(blackboard->get<double>("y") == 0.5);
  }

  // If の else
  {
    auto blackboard = std::make_shared<Blackboard>();
    auto tree = fixture.build(
        "<Sequence>"
        "<Script code='n := 2'/>"
        "<Fallback>"
        "  <If if='n == 1' else='Failure'><Script code='r := 10'/></If>"
        "  <If if='n == 2 &amp;&amp; r == 0' else='Failure'><Script code='r := 20'/></If>"
        "</Fallback>"
        "<If if='r == 20' else='Failure'><Script code='s := 1'/></If>"
        "<If if='false' else='SUCCESS'><Script code='r := 99'/></If>"
        "</Sequence>",
        blackboard);

    CHECK(tree->tick() == Status::Success);
    CHECK(blackboard->get<int64_t>("r") == 20);
    CHECK(blackboard->get<int64_t>("s") == 1);
  }

  // If は子が Running の間は評価し直さない
  {
    auto blackboard = std::make_shared<Blackboard>();
    blackboard->set<bool>("go", true);
    Fixture other_fixture;
    auto tree = other_fixture.build("<If if='go' else='Failure'><S/></If>", blackboard, "<Variable name='go' type='bool'/>");
    other_fixture.scripts[0]->behavior = [] { return Status::Running; };
    CHECK(tree->tick() == Status::Running);

    blackboard->set<bool>("go", false);
    CHECK(tree->tick() == Status::Running);

    other_fixture.scripts[0]->behavior = [] { return Status::Success; };
    CHECK(tree->tick() == Status::Success);
    tree->initialize();
    CHECK(tree->tick() == Status::Failure);  // 次に始めるときは評価する
  }

  // IfElse は真なら 1 番目、偽なら 2 番目の子。If は偽なら子を飛ばして Success
  {
    auto blackboard = std::make_shared<Blackboard>();
    auto tree = fixture.build(
        "<Sequence>"
        "<Script code='n := 2'/>"
        "<IfElse if='n == 1'><Script code='r := 10'/><Script code='r := 20'/></IfElse>"
        "<If if='r == 20'><Script code='s := 1'/></If>"
        "<If if='r == 10'><Script code='s := 99'/></If>"
        "<Script code='t := s + 1'/>"
        "</Sequence>",
        blackboard);

    CHECK(tree->tick() == Status::Success);
    CHECK(blackboard->get<int64_t>("r") == 20);
    CHECK(blackboard->get<int64_t>("s") == 1);
    CHECK(blackboard->get<int64_t>("t") == 2);
  }

  // IfElse は選んだ子が Running の間は評価し直さない
  {
    auto blackboard = std::make_shared<Blackboard>();
    blackboard->set<bool>("go", true);
    Fixture other_fixture;
    auto tree = other_fixture.build("<IfElse if='go'><S/><S/></IfElse>", blackboard, "<Variable name='go' type='bool'/>");
    other_fixture.scripts[0]->behavior = [] { return Status::Running; };
    CHECK(tree->tick() == Status::Running);

    blackboard->set<bool>("go", false);
    CHECK(tree->tick() == Status::Running);
    CHECK(other_fixture.scripts[1]->ticks == 0);

    other_fixture.scripts[0]->behavior = [] { return Status::Success; };
    CHECK(tree->tick() == Status::Success);

    // 次に始めるときは評価する
    tree->initialize();
    CHECK(tree->tick() == Status::Success);
    CHECK(other_fixture.scripts[1]->ticks == 1);
  }

  // While は子が Running の間も毎 tick 評価し、偽になれば子を止める
  {
    auto blackboard = std::make_shared<Blackboard>();
    Fixture other_fixture;
    auto tree = other_fixture.build(
        "<While if='speed &lt; 1.0'><S/></While>",
        blackboard,
        "<Variable name='speed' type='float' initial_value='0.5'/>");
    other_fixture.scripts[0]->behavior = [] { return Status::Running; };
    CHECK(tree->tick() == Status::Running);
    CHECK(tree->tick() == Status::Running);

    tree->post([](Blackboard& blackboard) { blackboard.set<double>("speed", 2.0); });
    CHECK(tree->tick() == Status::Failure);
    CHECK(other_fixture.scripts[0]->halts == 1);
  }

  // 別の分岐の Script の代入を、次の tick の While が見る
  {
    auto blackboard = std::make_shared<Blackboard>();
    Fixture other_fixture;
    auto tree = other_fixture.build(
        "<Parallel><While if='!stop'><S/></While>"
        "<Sequence><S/><Script code='stop := true'/></Sequence></Parallel>",
        blackboard,
        "<Variable name='stop' type='bool' initial_value='false'/>");
    other_fixture.scripts[0]->behavior = [] { return Status::Running; };
    other_fixture.scripts[1]->behavior = [] { return Status::Running; };
    CHECK(tree->tick() == Status::Running);

    other_fixture.scripts[1]->behavior = [] { return Status::Success; };
    CHECK(tree->tick() == Status::Running);  // この tick で stop := true
    CHECK(tree->tick() == Status::Failure);
    CHECK(other_fixture.scripts[0]->halts == 1);
  }

  // 葉のポートの型と突き合わせる
  {
    auto blackboard = std::make_shared<Blackboard>();
    auto tree = fixture.build("<Sequence><Script code='x := 3'/><TakeInteger x='{x}'/></Sequence>", blackboard);
    CHECK(tree->tick() == Status::Success);
    CHECK(blackboard->get<int>("x") == 3);  // ポートの int32 スロットをそのまま使う

    CHECK(has(error_of([&] { fixture.build("<Sequence><Script code='x := 2.5'/><TakeInteger x='{x}'/></Sequence>"); }),
              "t.xml:1:51: cannot assign float to 'x' (int)"));
  }

  // SubTree の引数: キーは付け替え、リテラルは定数になる
  {
    auto blackboard = std::make_shared<Blackboard>();
    auto tree = fixture.build_file(R"(<Kodama>
      <Tree id="M">
        <Variable name="count" type="int" initial_value="0"/>
        <Sequence><SubTree id="Inc" c="{count}" step="2"/><SubTree id="Inc" c="{count}" step="3"/></Sequence>
      </Tree>
      <Tree id="Inc">
        <Variable name="c" type="int"/>
        <Variable name="step" type="int"/>
        <If if="c &gt;= 0" else="Failure"><Script code="tmp := c; c += step"/></If>
      </Tree>
    </Kodama>)", "M", blackboard);

    CHECK(tree->tick() == Status::Success);
    CHECK(blackboard->get<int64_t>("count") == 5);
    CHECK(blackboard->get<int64_t>("Inc#2/tmp") == 2);

    CHECK(has(error_of([&] {
                fixture.build_file(R"(<Kodama><Tree id="M"><SubTree id="B" c="1"/></Tree>
      <Tree id="B"><Script code="c := 2"/></Tree></Kodama>)", "M");
              }),
              "cannot pass the literal '1' to key 'c' of tree 'B', which the tree writes"));
  }

  // <Variable>: 初期値、事前に set された値は上書きしない、型の不一致
  {
    auto blackboard = std::make_shared<Blackboard>();
    blackboard->set<int64_t>("ext", 7);
    auto tree = fixture.build(
        "<Script code='y := ext + base'/>",
        blackboard,
        "<Variable name='ext' type='int' initial_value='1'/><Variable name='base' type='int' initial_value='100'/>");
    tree->tick();
    CHECK(blackboard->get<int64_t>("y") == 107);

    auto second_blackboard = std::make_shared<Blackboard>();
    second_blackboard->set<std::string>("ext", "x");
    CHECK(has(error_of([&] { fixture.build("<If if='ext == 1'><S/></If>", second_blackboard, "<Variable name='ext' type='int'/>"); }),
              "t.xml:1:22: 'ext' is int here, but string in the blackboard"));
  }

  // 解析時のエラー（属性の中の位置まで出す）
  auto load_error = [&](const std::string& body, const std::string& variables = "") {
    return error_of([&] { fixture.build(body, nullptr, variables); });
  };

  CHECK(has(load_error("<If if='a == '><S/></If>"), "t.xml:1:35: unexpected end of expression"));
  CHECK(has(load_error("<If if='a &amp;&amp; @'><S/></If>"), "t.xml:1:43: unexpected character '@'"));
  CHECK(has(load_error("<Script code='x := 1 y := 2'/>"), "t.xml:1:43: expected ';'"));
  CHECK(has(load_error("<Sequence><Script code='n := 1'/><If if='n == true'><S/></If></Sequence>"),
            "t.xml:1:65: cannot compare int with bool"));
  CHECK(has(load_error("<Sequence><Script code='n := 1'/><While if='n + 1'><S/></While></Sequence>"),
            "condition must be bool, got int"));
  CHECK(has(load_error("<Sequence><Script code='n := 1'/><Script code='n := \"a\"'/></Sequence>"),
            "cannot assign string to 'n' (int)"));
  CHECK(has(load_error("<Script code='f := 1.5 % 2'/>"), "'%' needs int operands"));
  CHECK(has(load_error("<Script code='b := true; b += 1'/>"), "'b' is bool, not a number"));
  CHECK(has(load_error("<Script code='v := 1'/>", "<Variable name='v' type='bool'/>"), "cannot assign int to 'v' (bool)"));
  CHECK(has(load_error("<Script code='x := 1'/>", "<Variable name='x' type='int' initial_value='1.5'/>"),
            "initial_value '1.5' is not a int"));
  CHECK(has(load_error("<If if='true' else='RUNNING'><Script code='x := 1'/></If>"), "<If> else must be Success or Failure"));
  CHECK(has(load_error("<While if='true' else='Running'><Script code='x := 1'/></While>"), "<While> else must be Success or Failure"));
  CHECK(has(load_error("<IfElse><Script code='x := 1'/><Script code='x := 2'/></IfElse>"), "<IfElse> requires 'if'"));
  CHECK(has(load_error("<IfElse if='true'><Script code='x := 1'/></IfElse>"), "<IfElse> must have exactly two children"));
  CHECK(has(load_error("<IfElse if='true'><Script code='x := 1'/><Script code='x := 2'/><Script code='x := 3'/></IfElse>"),
            "<IfElse> must have exactly two children"));
  CHECK(has(load_error("<If if='true'/>"), "<If> must have exactly one child"));
  CHECK(has(load_error("<If if='true' then='Failure'><Script code='x := 1'/></If>"), "<If> has no attribute 'then'"));

  // 何も定義しない変数は、解析時にエラー
  CHECK(has(load_error("<If if='typo &gt; 0'><S/></If>"), "t.xml:1:30: nothing defines 'typo'"));

  // 入口でないツリーも単体で検査する。引数で渡す変数も <Variable> で型を宣言する
  CHECK(has(error_of([&] {
              fixture.build_file(
                  "<Kodama><Tree id='M'><Variable name='n' type='int'/><SubTree id='P' v='{n}'/></Tree>"
                  "<Tree id='P'><If if='v &gt; 0'><S/></If></Tree></Kodama>",
                  "M");
            }),
            "nothing defines 'v'"));
  CHECK(fixture
            .build_file(
                "<Kodama><Tree id='M'><Variable name='n' type='int'/><SubTree id='P' v='{n}'/></Tree>"
                "<Tree id='P'><Variable name='v' type='int'/><If if='v &gt; 0'><S/></If></Tree></Kodama>",
                "M")
            ->size() == 2);

  // 葉のポートが定義していれば通る
  {
    auto tree = fixture.build("<Sequence><TakeInteger x='{v}'/><If if='v &gt; 0'><S/></If></Sequence>");
    CHECK(tree->size() == 4);
  }

  // 式の中の Condition の呼び出し: 引数はキー（波括弧なし）かリテラル。&& と || は短絡する
  {
    auto blackboard = std::make_shared<Blackboard>();
    blackboard->set("n", 0);
    Fixture other_fixture;
    auto tree = other_fixture.build(
        "<Sequence>"
        "<Script code='a := IsPositive(x: n); b := !IsPositive(x: -3) &amp;&amp; IsPositive( x : 7 )'/>"
        "<If if='a || IsPositive(x: n)' else='Success'><Script code='c := 1'/></If>"
        "</Sequence>",
        blackboard);

    CHECK(tree->tick() == Status::Success);
    CHECK(blackboard->get<bool>("a") == false && blackboard->get<bool>("b") == true);
    CHECK(!blackboard->has("c") || blackboard->get<int64_t>("c") == 0);
    CHECK(other_fixture.conditions.size() == 4);
    for (auto* condition : other_fixture.conditions) CHECK(condition->evaluations == 1);

    blackboard->set("n", 5);
    tree->initialize();
    CHECK(tree->tick() == Status::Success);
    CHECK(blackboard->get<bool>("a") == true && blackboard->get<int64_t>("c") == 1);
    CHECK(other_fixture.conditions[3]->evaluations == 1);  // a が真なので呼ばない
  }

  // 呼び出しの書き方の誤り
  CHECK(has(load_error("<If if='IsPositive(x 1)'><S/></If>"), "t.xml:1:43: expected ':' after the argument name"));
  CHECK(has(load_error("<If if='IsPositive(x: 1 y: 2)'><S/></If>"), "expected ',' or ')'"));
  CHECK(has(load_error("<If if='IsPositive(x: n + 1)'><S/></If>", "<Variable name='n' type='int'/>"), "expected ',' or ')'"));
  CHECK(has(load_error("<If if='IsPositive(1)'><S/></If>"), "expected an argument name (port: value)"));
  CHECK(has(load_error("<If if='IsPositive(x: -n)'><S/></If>", "<Variable name='n' type='int'/>"), "cannot negate a key"));
  CHECK(has(load_error("<If if='IsPositive(x: (1))'><S/></If>"), "an argument must be a key or a literal"));
  CHECK(has(load_error("<If if='IsPositive(x: 1'><S/></If>"), "t.xml:1:"));
  CHECK(has(load_error("<If if='IsPositive(x: 1) + 1 &gt; 0'><S/></If>"), "t.xml:1:"));

  return report();
}
