// Analyzer が作る IR（SubTree の展開・キーの付け替え・書き換え）と、位置付きのエラーを確かめる
#include <string>

#include "builder/analyzer/analyzer.hpp"
#include "builder/component_registry.hpp"
#include "builder/ir/action.hpp"
#include "builder/ir/if.hpp"
#include "builder/ir/multiple_children_node.hpp"
#include "builder/ir/parallel.hpp"
#include "builder/ir/parallel_all.hpp"
#include "builder/ir/repeat.hpp"
#include "builder/ir/single_child_node.hpp"
#include "builder/ir/timeout.hpp"
#include "builder/ir/while.hpp"
#include "builder/parser/xml_parser.hpp"
#include "core/as.hpp"
#include "script/ast/binary.hpp"
#include "script/ast/call.hpp"
#include "support/helpers.hpp"

using namespace test;
using namespace kodama::builder;

struct Copy : Action {
  In<std::string> in{this, "in"};
  Out<std::string> out{this, "out"};

  Status on_tick() override {
    out.set(*in);
    return Status::Success;
  }
};

// 行きがけ順に、T のノードを集める
template <typename T>
static void collect(const ir::Node& node, std::vector<const T*>& found) {
  if (auto* target = as<T>(node)) found.push_back(target);

  if (auto* parent = dynamic_cast<const ir::SingleChildNode*>(&node)) collect(*parent->child, found);
  if (auto* parent = dynamic_cast<const ir::MultipleChildrenNode*>(&node)) {
    for (auto& child : parent->children) collect(*child, found);
  }
}

template <typename T>
static std::vector<const T*> nodes_of(const ir::Tree& tree) {
  std::vector<const T*> found;
  collect(*tree.root, found);
  return found;
}

static std::vector<const ir::Action*> actions(const ir::Tree& tree) { return nodes_of<ir::Action>(tree); }

static Attributes attributes(const ir::Action& action) {
  Attributes out;
  for (auto& [name, argument] : action.ports) {
    out.emplace_back(name, argument.form == ir::Argument::Form::Key ? "{" + argument.text + "}" : argument.text);
  }
  return out;
}

int main() {
  ComponentRegistry registry;
  registry.add<Script>("S", ComponentCategory::Action);
  registry.add<IsPositive>("IsPositive", ComponentCategory::Condition);
  registry.add<Copy>("Copy", ComponentCategory::Action);

  auto analyze = [&](const std::string& xml, std::string_view entry) {
    return Analyzer(registry, {}, {}).analyze(xml::parse(xml, "t.xml"), entry);
  };

  auto error_of_xml = [&](const std::string& xml) { return error_of([&] { Analyzer(registry, {}, {}).check(xml::parse(xml, "t.xml")); }); };

  // 基本: 制御ノード・パラメータ・葉の属性
  {
    auto tree = analyze(R"xml(<Kodama><Tree id="A">
      <While if="IsPositive(x: v) &amp;&amp; IsPositive(x: -2)" else="Success">
        <Timeout milliseconds="3000"><Repeat cycles="-1"><S/></Repeat></Timeout>
      </While></Tree></Kodama>)xml", "A");

    auto* root = as<ir::While>(*tree.root);
    CHECK(root && root->otherwise == Status::Success && root->loop_count == -1);

    auto* condition = as<script::Binary>(*root->condition);
    CHECK(condition && condition->binary_operator == script::BinaryOperator::And);

    auto* call = as<script::Call>(*condition->left);
    CHECK(call && call->condition == "IsPositive" && call->arguments.size() == 1);
    CHECK(call->arguments[0].port == "x" && call->arguments[0].is_key && call->arguments[0].text == "v");
    CHECK(call->location.line == 2 && call->location.column == 18);

    const script::CallArgument& negative = as<script::Call>(*condition->right)->arguments[0];
    CHECK(!negative.is_key && negative.text == "-2");

    auto* timeout = as<ir::Timeout>(*root->child);
    CHECK(timeout && timeout->milliseconds == 3000);

    auto* repeat = as<ir::Repeat>(*timeout->child);
    CHECK(repeat && repeat->limit == -1 && repeat->child->name == "S");

    auto found = actions(tree);
    CHECK(found[0]->name == "S" && attributes(*found[0]).empty());
    CHECK(found[0]->location.line == 3 && found[0]->location.column == 58);

    // 呼び出しの引数のポートの型で、キーの型が決まる
    CHECK(*tree.keys["v"]->type == typeid(int));
  }

  // Parallel のしきい値は、子の数から確定した値にする
  {
    auto tree = analyze(R"xml(<Kodama><Tree id="A"><Sequence>
      <Parallel success_count="-1" failure_count="1"><S/><S/><S/></Parallel>
      <Parallel success_count="2" failure_count="-1"><S/><S/><S/></Parallel>
      <ParallelAll max_failures="2"><S/><S/><S/></ParallelAll>
      </Sequence></Tree></Kodama>)xml", "A");

    auto parallels = nodes_of<ir::Parallel>(tree);
    CHECK(parallels.size() == 2);

    // 全部成功で成功 / 1つ失敗で失敗
    CHECK(parallels[0]->success_threshold == 3 && parallels[0]->failure_threshold == 1);
    // 2つ成功で成功 / 2つ失敗で成功に届かないので失敗（-1 の 3 を切り詰める）
    CHECK(parallels[1]->success_threshold == 2 && parallels[1]->failure_threshold == 2);

    // ParallelAll は全部の終了を待つ
    auto parallel_alls = nodes_of<ir::ParallelAll>(tree);
    CHECK(parallel_alls.size() == 1 && parallel_alls[0]->failure_threshold == 2);
  }

  // SubTree 展開とキーの付け替え
  {
    auto tree = analyze(R"xml(<Kodama>
  <Tree id="Main">
    <While if="IsPositive(x: battery)">
      <Sequence>
        <Parallel success_count="-1" failure_count="1">
          <SubTree id="Approach" goal="{target}" gain="3" last_gain="{@last_gain}" level="2"/>
          <Retry attempts="2"><S/></Retry>
        </Parallel>
        <SubTree id="Approach" goal="{home}" _autoremap="true"/>
        <SubTree id="Approach" goal="{home}" level="{battery}"/>
      </Sequence>
    </While>
  </Tree>
  <Tree id="Approach">
    <Timeout milliseconds="1000">
      <Sequence>
        <Copy in="{goal}" out="{tmp}"/>
        <Copy in="{gain}" out="{last_gain}"/>
        <If if="IsPositive(x: level) || IsPositive(x: 1)"><S/></If>
      </Sequence>
    </Timeout>
  </Tree>
</Kodama>)xml", "Main");

    std::vector<Attributes> copies;
    for (auto* action : actions(tree))
      if (action->type == "Copy") copies.push_back(attributes(*action));
    CHECK(copies.size() == 6);

    // 1回目: goal は {target}、gain はリテラル、tmp は非公開、@ は根
    CHECK(copies[0] == Attributes({{"in", "{target}"}, {"out", "{Approach#1/tmp}"}}));
    CHECK(copies[1] == Attributes({{"in", "3"}, {"out", "{last_gain}"}}));

    // 2回目: _autoremap で外と共有
    CHECK(copies[2] == Attributes({{"in", "{home}"}, {"out", "{tmp}"}}));
    CHECK(copies[3] == Attributes({{"in", "{gain}"}, {"out", "{last_gain}"}}));

    CHECK(actions(tree)[1]->name == "Approach/Copy");

    // 式の中の呼び出しの引数も、ポートと同じく付け替える。リテラルを渡せばリテラルになる
    std::vector<std::string> levels;
    for (auto* guard : nodes_of<ir::If>(tree)) {
      auto& condition = *as<script::Binary>(*guard->condition);
      const script::CallArgument& level = as<script::Call>(*condition.left)->arguments[0];
      levels.push_back(level.is_key ? "{" + level.text + "}" : level.text);

      // リテラルの引数はそのまま
      const script::CallArgument& literal = as<script::Call>(*condition.right)->arguments[0];
      CHECK(!literal.is_key && literal.text == "1");
    }
    CHECK(levels == std::vector<std::string>({"2", "{level}", "{battery}"}));
    CHECK(*tree.keys["battery"]->type == typeid(int));
  }

  // 非公開キーの番号は <Tree> ごとに 1 から振る
  {
    const std::string xml = R"(<Kodama>
      <Tree id="M"><Sequence><SubTree id="P"/><SubTree id="Q"/></Sequence></Tree>
      <Tree id="Q"><SubTree id="P"/></Tree>
      <Tree id="P"><Copy in="a" out="{o}"/></Tree></Kodama>)";
    auto m = analyze(xml, "M");
    auto q = analyze(xml, "Q");
    CHECK(attributes(*actions(m)[0])[1].second == "{P#1/o}");
    CHECK(attributes(*actions(q)[0])[1].second == "{P#1/o}");
  }

  // ネストした SubTree: 引数は呼び出し側のスコープで解決する
  {
    auto tree = analyze(R"(<Kodama>
      <Tree id="M"><SubTree id="A" p="{x}"/></Tree>
      <Tree id="A"><SubTree id="B" q="{p}"/></Tree>
      <Tree id="B"><Sequence><Copy in="{q}" out="{r}"/></Sequence></Tree></Kodama>)", "M");

    auto found = actions(tree);
    CHECK(attributes(*found[0]) == Attributes({{"in", "{x}"}, {"out", "{A#1/B#1/r}"}}));
    CHECK(found[0]->name == "A/B/Copy");
  }

  // 入口のツリーを選ぶ
  {
    auto tree = analyze("<Kodama><Tree id='A'><S/></Tree><Tree id='B'><Copy in='1' out='{o}'/></Tree></Kodama>", "B");
    CHECK(tree.keys.count("o"));
  }

  // エラーは位置付き
  CHECK(has(error_of_xml("<Kodama><Tree id=\"A\">\n  <Sequence>\n</Tree></Kodama>"), "t.xml:3:1: mismatched closing tag"));
  CHECK(has(error_of_xml("<Kodama><Tree id=\"A\"><Inverter/></Tree></Kodama>"), "t.xml:1:22: <Inverter> must have exactly one child"));
  CHECK(has(error_of_xml("<Kodama><Tree id=\"A\"><Sequence/></Tree></Kodama>"), "at least one child"));
  CHECK(has(error_of_xml("<Kodama><Tree id=\"A\"><Timeout><S/></Timeout></Tree></Kodama>"), "requires 'milliseconds'"));
  CHECK(has(error_of_xml("<Kodama><Tree id=\"A\"><Timeout milliseconds=\"1s\"><S/></Timeout></Tree></Kodama>"), "not an integer"));
  CHECK(has(error_of_xml("<Kodama><Tree id=\"A\"><Sequence foo=\"1\"><S/></Sequence></Tree></Kodama>"), "no attribute 'foo'"));
  CHECK(has(error_of_xml("<Kodama><Tree id=\"A\"><SubTree id=\"B\"/></Tree></Kodama>"), "unknown tree 'B'"));
  CHECK(has(error_of_xml("<Kodama>"
                         "<Tree id=\"A\"><SubTree id=\"B\"/></Tree>"
                         "<Tree id=\"B\"><SubTree id=\"A\"/></Tree>"
                         "</Kodama>"),
            "recursive SubTree"));
  CHECK(has(error_of_xml("<Kodama main=\"A\"><Tree id=\"A\"><S/></Tree></Kodama>"), "<Kodama> has no attribute 'main'"));
  CHECK(has(error_of([&] { analyze("<Kodama><Tree id=\"A\"><S/></Tree></Kodama>", "Z"); }), "unknown tree 'Z'"));
  CHECK(has(error_of_xml("<Kodama><Tree id=\"A\"><S/></Tree><Tree id=\"A\"><S/></Tree></Kodama>"), "duplicate tree 'A'"));
  CHECK(has(error_of_xml("<Kodama><Tree id=\"A\"><S/><S/></Tree></Kodama>"), "exactly one child"));
  CHECK(has(error_of_xml("<Kodama><Tree id=\"A\"><S a=\"1\" a=\"2\"/></Tree></Kodama>"), "t.xml:1:31: duplicate attribute"));
  CHECK(has(error_of_xml("<Kodama><Tree id=\"A\"><S/></Tree>"), "unclosed element <Kodama>"));
  CHECK(has(error_of_xml("<Kodama><Tree id=\"A\">hello<S/></Tree></Kodama>"), "unexpected text"));
  CHECK(has(error_of_xml("<root/>"), "root element must be <Kodama>"));
  CHECK(has(error_of_xml("<Kodama><Tree id='A'><Sequence><Nope/></Sequence></Tree></Kodama>"),
            "t.xml:1:32: unknown node type 'Nope'"));

  // name 属性はない。ノード名は要素名（SubTree の中は「id/」を付ける）で決まる
  CHECK(has(error_of_xml("<Kodama><Tree id='A'><Sequence name='x'><S/></Sequence></Tree></Kodama>"), "<Sequence> has no attribute 'name'"));
  CHECK(has(error_of_xml("<Kodama><Tree id='A'><Inverter name='x'><S/></Inverter></Tree></Kodama>"), "<Inverter> has no attribute 'name'"));
  CHECK(has(error_of_xml("<Kodama><Tree id='A'><Script name='x' code='a := 1'/></Tree></Kodama>"), "<Script> has no attribute 'name'"));
  CHECK(has(error_of_xml("<Kodama><Tree id='A'><S name='x'/></Tree></Kodama>"), "name"));
  CHECK(has(error_of_xml("<Kodama><Tree id='A'><SubTree id='B' name='x'/></Tree><Tree id='B'><S/></Tree></Kodama>"),
            "tree 'B' has no key 'name'"));

  // ツリーごとの <Variable>: 非公開キーになれば名前を付け替えて初期値を引き継ぎ、呼び出し側につながれば使わない
  {
    auto tree = analyze(R"(<Kodama>
      <Tree id="M">
        <Variable name="shared" type="int" initial_value="7"/>
        <Sequence><SubTree id="P" a="{shared}"/><SubTree id="P" b="2.5"/></Sequence>
      </Tree>
      <Tree id="P">
        <Variable name="a" type="int" initial_value="1"/>
        <Variable name="b" type="float" initial_value="0.5"/>
        <Script code="a += 1; c := b * 2"/>
      </Tree></Kodama>)", "M");

    std::vector<std::string> names;
    for (auto& variable : tree.variables) names.push_back(variable.name + "=" + *variable.initial_value);
    CHECK(names == std::vector<std::string>({"shared=7", "P#1/b=0.5", "P#2/a=1"}));
    CHECK(*tree.keys["P#1/c"]->type == typeid(double));
  }

  // 呼び出し先が SubTree の先で書き込むキーには、リテラルを渡せない
  CHECK(has(error_of_xml("<Kodama>"
                         "<Tree id='W'><SubTree id='M' shared='1'/></Tree>"
                         "<Tree id='M'><SubTree id='P' a='{shared}'/></Tree>"
                         "<Tree id='P'><Script code='a := 1'/></Tree></Kodama>"),
            "cannot pass the literal '1' to key 'shared' of tree 'M', which the tree writes"));

  // リテラルの引数は呼び出し先のキーの型で読む
  {
    auto tree = analyze(R"(<Kodama>
      <Tree id="M"><SubTree id="P" x="2"/></Tree>
      <Tree id="P"><Variable name="x" type="float"/><Script code="y := x / 4"/></Tree></Kodama>)", "M");
    CHECK(*tree.keys["P#1/y"]->type == typeid(double));
  }

  // 呼び出し先の展開済みの木を使い回しても、入れ子の付け替えは呼び出しごとに分かれる
  {
    auto tree = analyze(R"(<Kodama>
      <Tree id="M"><Sequence><SubTree id="C"/><SubTree id="A" x="5"/><SubTree id="A" x="{n}"/></Sequence></Tree>
      <Tree id="C"><Sequence><Copy in="a" out="{y}"/><SubTree id="R"/></Sequence></Tree>
      <Tree id="R"><SubTree id="W" r="{@y}"/></Tree>
      <Tree id="W"><Copy in="b" out="{r}"/></Tree>
      <Tree id="A"><SubTree id="B" r="{x}"/></Tree>
      <Tree id="B"><Sequence><Copy in="{r}" out="{o}"/><Script code="w := o"/></Sequence></Tree></Kodama>)", "M");

    auto found = actions(tree);
    CHECK(found.size() == 4);

    // C の y は非公開、R から {@y} で渡した y は根
    CHECK(attributes(*found[0])[1].second == "{C#1/y}");
    CHECK(attributes(*found[1])[1].second == "{y}");
    CHECK(found[1]->name == "C/R/W/Copy");

    // 番号は呼び出し側の <Tree> ごとに振り、リテラルと {key} は呼び出しごとに渡る
    CHECK((attributes(*found[2]) == Attributes{{"in", "5"}, {"out", "{A#1/B#1/o}"}}));
    CHECK((attributes(*found[3]) == Attributes{{"in", "{n}"}, {"out", "{A#2/B#1/o}"}}));
    CHECK(tree.keys.count("A#1/B#1/w") && tree.keys.count("A#2/B#1/w"));
  }

  // リテラルの引数は、入れ子の SubTree の先のスクリプトでも呼び出し先のキーの型で読む
  {
    auto tree = analyze(R"(<Kodama>
      <Tree id="M"><SubTree id="A" x="2"/></Tree>
      <Tree id="A"><SubTree id="B" v="{x}"/></Tree>
      <Tree id="B"><Variable name="v" type="float"/><Script code="w := v / 4"/></Tree></Kodama>)", "M");
    CHECK(*tree.keys["A#1/B#1/w"]->type == typeid(double));
  }

  // _autoremap は _ で始まるキーをつながない
  {
    auto tree = analyze(R"(<Kodama>
      <Tree id="M"><SubTree id="P" _autoremap="true"/></Tree>
      <Tree id="P"><Sequence><Copy in="a" out="{o}"/><Copy in="a" out="{_t}"/></Sequence></Tree></Kodama>)", "M");
    auto found = actions(tree);
    CHECK(attributes(*found[0])[1].second == "{o}");
    CHECK(attributes(*found[1])[1].second == "{P#1/_t}");
  }

  // 引数は呼び出し先のシグネチャで検査する
  CHECK(has(error_of_xml("<Kodama><Tree id='M'><SubTree id='P' nope='{x}'/></Tree>"
                         "<Tree id='P'><Copy in='a' out='{o}'/></Tree></Kodama>"),
            "t.xml:1:22: tree 'P' has no key 'nope'"));
  CHECK(has(error_of_xml("<Kodama><Tree id='M'><Sequence><SubTree id='P' x='{k}'/><If if='IsPositive(x: k)'><S/></If></Sequence></Tree>"
                         "<Tree id='P'><Copy in='{x}' out='{o}'/></Tree></Kodama>"),
            "'k' is int here, but string"));
  {
    auto tree = analyze("<Kodama><Tree id='M'><SubTree id='P' o='{@r}'/></Tree><Tree id='P'><If if='IsPositive(x: o)'><S/></If></Tree></Kodama>", "M");
    CHECK(*tree.keys["r"]->type == typeid(int));
  }
  CHECK(has(error_of([&] {
              analyze("<Kodama><Tree id='M'><Sequence><SubTree id='P' o='{@r}'/><Copy in='a' out='{r}'/></Sequence></Tree>"
                      "<Tree id='P'><If if='IsPositive(x: o)'><S/></If></Tree></Kodama>",
                      "M");
            }),
            "'@r' is int here, but"));

  // @ は SubTree の引数でだけ使える
  CHECK(has(error_of_xml("<Kodama><Tree id='A'><Copy in='{@x}' out='{o}'/></Tree></Kodama>"), "'@' can only be used in SubTree arguments"));
  CHECK(has(error_of_xml("<Kodama><Tree id='A'><Script code='@x := 1'/></Tree></Kodama>"), "'@' can only be used in SubTree arguments"));
  CHECK(has(error_of_xml("<Kodama><Tree id='A'><If if='@x &gt; 1'><S/></If></Tree></Kodama>"), "'@' can only be used in SubTree arguments"));
  CHECK(has(error_of_xml("<Kodama><Tree id='A'><If if='IsPositive(x: @x)'><S/></If></Tree></Kodama>"), "'@' can only be used in SubTree arguments"));

  // <Variable> は <Tree> の中で、ノードより前に置く
  CHECK(has(error_of_xml("<Kodama><Variable name='v' type='int'/><Tree id='A'><S/></Tree></Kodama>"), "<Variable> must be inside <Tree>"));
  CHECK(has(error_of_xml("<Kodama><Tree id='A'><S/><Variable name='v' type='int'/></Tree></Kodama>"), "must come before the node"));

  // エンティティとコメント
  {
    auto tree = analyze("<Kodama><!-- c --><Tree id='A'><Copy in='a&lt;b &amp; &quot;c&quot;' out='{o}'/></Tree></Kodama>", "A");
    CHECK(attributes(*actions(tree)[0])[0].second == "a<b & \"c\"");
  }

  // 登録内容を知らない検査ツール用: 未登録の種別のポートは検査しない
  {
    auto tree = Analyzer(registry, {}, {false}).analyze(
        xml::parse("<Kodama><Tree id='A'><Sequence><Nope a='{k}'/><While if='k &gt; 0 &amp;&amp; Unknown(a: k, b: 1)'><Deco><S/></Deco></While>"
                   "</Sequence></Tree></Kodama>",
                   "t.xml"),
        "A");
    CHECK(actions(tree)[0]->type == "Nope");
  }
  CHECK(has(error_of_xml("<Kodama><Tree id='A'><If if='Unknown(a: 1)'><S/></If></Tree></Kodama>"), "t.xml:1:30: unknown condition 'Unknown'"));

  // 廃止した要素は、代わりの書き方を示して止める
  CHECK(has(error_of_xml("<Kodama><Tree id='A'><ReactiveSequence><S/></ReactiveSequence></Tree></Kodama>"),
            "t.xml:1:22: <ReactiveSequence> was removed: guard the work with <While"));
  CHECK(has(error_of_xml("<Kodama><Tree id='A'><ReactiveFallback><S/></ReactiveFallback></Tree></Kodama>"), "<ReactiveFallback> was removed"));
  CHECK(has(error_of_xml("<Kodama><Tree id='A'><Condition if='true'/></Tree></Kodama>"), "<Condition> was removed: use <If"));
  CHECK(has(error_of_xml("<Kodama><Tree id='A'><Precondition if='true'><S/></Precondition></Tree></Kodama>"), "<Precondition> was removed"));

  // If・While の形
  CHECK(has(error_of_xml("<Kodama><Tree id='A'><If if='true'><S/><S/></If></Tree></Kodama>"), "<If> must have exactly one child"));
  CHECK(has(error_of_xml("<Kodama><Tree id='A'><While if='true'/></Tree></Kodama>"), "<While> must have exactly one child"));
  CHECK(has(error_of_xml("<Kodama><Tree id='A'><While><S/></While></Tree></Kodama>"), "<While> requires 'if'"));
  CHECK(has(error_of_xml("<Kodama><Tree id='A'><If if='true' else='Running'><S/></If></Tree></Kodama>"), "<If> else must be Success or Failure"));
  CHECK(has(error_of_xml("<Kodama><Tree id='A'><While if='true' then='x'><S/></While></Tree></Kodama>"), "no attribute 'then'"));

  // Condition は式の中でだけ呼べ、Action は式の中で呼べない
  CHECK(has(error_of_xml("<Kodama><Tree id='A'><IsPositive x='1'/></Tree></Kodama>"),
            "t.xml:1:22: 'IsPositive' is a condition: call it inside <If if=\"...\"> or <While if=\"...\">"));
  CHECK(has(error_of_xml("<Kodama><Tree id='A'><If if='S()'><S/></If></Tree></Kodama>"),
            "'S' is not a condition (register it with register_condition)"));
  CHECK(has(error_of_xml("<Kodama><Tree id='A'><Script code='b := S()'/></Tree></Kodama>"), "'S' is not a condition"));

  // 呼び出しの引数はポートとして検査する
  CHECK(has(error_of_xml("<Kodama><Tree id='A'><If if='IsPositive()'><S/></If></Tree></Kodama>"), "IsPositive requires argument 'x'"));
  CHECK(has(error_of_xml("<Kodama><Tree id='A'><If if='IsPositive(x: 1, y: 2)'><S/></If></Tree></Kodama>"), "IsPositive has no port 'y'"));
  CHECK(has(error_of_xml("<Kodama><Tree id='A'><If if='IsPositive(x: 1, x: 2)'><S/></If></Tree></Kodama>"), "argument 'x' is given twice"));
  CHECK(has(error_of_xml("<Kodama><Tree id='A'><If if='IsPositive(x: 1.5)'><S/></If></Tree></Kodama>"),
            "port 'x' of IsPositive: cannot read '1.5' as int"));
  CHECK(has(error_of_xml("<Kodama><Tree id='A'><If if='IsPositive(x: \"a\")'><S/></If></Tree></Kodama>"), "cannot read 'a' as int"));
  CHECK(has(error_of_xml("<Kodama><Tree id='A'><Sequence><Copy in='a' out='{k}'/><If if='IsPositive(x: k)'><S/></If></Sequence></Tree></Kodama>"),
            "'k' is int here, but string"));

  // 複数の定義ファイル: SubTree はファイルをまたいで引け、エラーは要素のあるファイルを指す
  {
    auto analyze_files = [&](const std::string& main_xml, const std::string& move_xml, std::string_view entry) {
      xml::Element main_document = xml::parse(main_xml, "main.xml");
      xml::Element move_document = xml::parse(move_xml, "move.xml");
      return Analyzer(registry, {}, {}).analyze({&main_document, &move_document}, entry);
    };

    auto tree = analyze_files(
        "<Kodama><Tree id='Main'><SubTree id='Move' in='{goal}'/></Tree></Kodama>",
        "<Kodama><Tree id='Move'><Copy in='{in}' out='{result}'/></Tree></Kodama>", "Main");
    auto main_actions = actions(tree);
    CHECK(main_actions.size() == 1 && main_actions[0]->type == "Copy");
    CHECK((attributes(*main_actions[0]) == Attributes{{"in", "{goal}"}, {"out", "{Move#1/result}"}}));

    CHECK(has(error_of([&] {
                analyze_files(
                    "<Kodama><Tree id='Main'><SubTree id='Move'/></Tree></Kodama>", "<Kodama><Tree id='Move'><Nope/></Tree></Kodama>", "Main");
              }),
              "move.xml:1:25: unknown node type 'Nope'"));

    CHECK(has(error_of([&] {
                analyze_files("<Kodama><Tree id='A'><S/></Tree></Kodama>", "<Kodama><Tree id='A'><S/></Tree></Kodama>", "A");
              }),
              "move.xml:1:9: duplicate tree 'A', already defined in main.xml:1:9"));
  }

  return report();
}
