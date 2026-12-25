// 最適化（ノードの組み立て直しとスクリプトの定数の畳み込み）が作る木を確かめる。
// 最適化しても実行結果が変わらないことは test_reference_fuzz が確かめる
#include <cstdio>
#include <memory>
#include <string>

#include "builder/analyzer/analyzer.hpp"
#include "builder/component_registry.hpp"
#include "builder/ir/action.hpp"
#include "builder/ir/constant.hpp"
#include "builder/ir/control.hpp"
#include "builder/ir/custom_control.hpp"
#include "builder/ir/custom_decorator.hpp"
#include "builder/ir/decorator.hpp"
#include "builder/ir/delay.hpp"
#include "builder/ir/if.hpp"
#include "builder/ir/if_else.hpp"
#include "builder/ir/parallel.hpp"
#include "builder/ir/parallel_all.hpp"
#include "builder/ir/repeat.hpp"
#include "builder/ir/retry.hpp"
#include "builder/ir/script.hpp"
#include "builder/ir/switch.hpp"
#include "builder/ir/timeout.hpp"
#include "builder/ir/while.hpp"
#include "builder/optimizer/optimizer.hpp"
#include "builder/optimizer/script_fold_optimizer.hpp"
#include "builder/parser/xml_parser.hpp"
#include "core/as.hpp"
#include "script/ast/binary.hpp"
#include "script/ast/boolean_literal.hpp"
#include "script/ast/call.hpp"
#include "script/ast/case_literal.hpp"
#include "script/ast/conditional.hpp"
#include "script/ast/float_literal.hpp"
#include "script/ast/integer_literal.hpp"
#include "script/ast/string_literal.hpp"
#include "script/ast/unary.hpp"
#include "script/ast/variable.hpp"
#include "script/parser/parser.hpp"
#include "support/helpers.hpp"

using namespace test;
using namespace kodama::builder;

namespace {

std::string describe(const script::Expression& expression) {
  if (auto* literal = as<script::BooleanLiteral>(expression)) return literal->value ? "true" : "false";
  if (auto* literal = as<script::IntegerLiteral>(expression)) return std::to_string(literal->value);
  if (auto* literal = as<script::StringLiteral>(expression)) return "'" + literal->value + "'";
  if (auto* literal = as<script::CaseLiteral>(expression)) return "'" + literal->text + "'";
  if (auto* literal = as<script::FloatLiteral>(expression)) {
    char text[32];
    std::snprintf(text, sizeof text, "%g", literal->value);
    return std::string(text) + "f";
  }

  if (auto* variable = as<script::Variable>(expression)) return variable->key;
  if (auto* call = as<script::Call>(expression)) {
    std::string out = call->condition + "(";
    for (size_t index = 0; index < call->arguments.size(); index++) {
      const script::CallArgument& argument = call->arguments[index];
      out += (index ? ", " : "") + argument.port + ": " + (argument.is_key ? argument.text : "'" + argument.text + "'");
    }
    return out + ")";
  }

  if (auto* unary = as<script::Unary>(expression)) return symbol_of(unary->unary_operator) + describe(*unary->operand);
  if (auto* conditional = as<script::Conditional>(expression)) {
    return "(" + describe(*conditional->condition) + " ? " + describe(*conditional->when_true) + " : " + describe(*conditional->when_false) + ")";
  }

  auto& binary = dynamic_cast<const script::Binary&>(expression);
  return "(" + describe(*binary.left) + " " + symbol_of(binary.binary_operator) + " " + describe(*binary.right) + ")";
}

std::string status_text(const Status status) { return status == Status::Success ? "Success" : "Failure"; }

std::string head_of(const ir::SingleChildNode& node) {
  if (auto* decorator = as<ir::Decorator>(node)) return kind_name(decorator->kind);
  if (auto* custom = as<ir::CustomDecorator>(node)) return custom->type;
  if (auto* if_node = as<ir::If>(node)) return "If[" + describe(*if_node->condition) + "|" + status_text(if_node->otherwise) + "]";
  if (auto* while_node = as<ir::While>(node)) return "While[" + describe(*while_node->condition) + "|" + status_text(while_node->otherwise) + "]";
  if (as<ir::Repeat>(node)) return "Repeat";
  if (as<ir::Retry>(node)) return "Retry";
  if (as<ir::Timeout>(node)) return "Timeout";
  if (as<ir::Delay>(node)) return "Delay";
  return "?";
}

std::string head_of(const ir::MultipleChildrenNode& node) {
  if (auto* control = as<ir::Control>(node)) return kind_name(control->kind);
  if (auto* custom = as<ir::CustomControl>(node)) return custom->type;
  if (as<ir::Parallel>(node)) return "Parallel";
  if (as<ir::ParallelAll>(node)) return "ParallelAll";
  if (auto* if_else = as<ir::IfElse>(node)) return "IfElse[" + describe(*if_else->condition) + "]";

  if (auto* switch_node = as<ir::Switch>(node)) {
    std::string out;
    for (auto& condition : switch_node->cases) out += (out.empty() ? "" : ", ") + describe(*condition);
    return "Switch[" + out + "]";
  }
  return "?";
}

// 木を "Sequence(S, If[(x > 0)|Success](S))" のような文字列にする。If・While は [条件|else]、<Script> は {代入}、定数は Success / Failure
std::string describe(const ir::Node& node) {
  if (auto* action = as<ir::Action>(node)) return action->type;
  if (auto* constant = as<ir::Constant>(node)) return status_text(constant->status);

  if (auto* script = as<ir::Script>(node)) {
    std::string out;
    for (auto& statement : script->statements) out += (out.empty() ? "" : "; ") + statement.variable + " = " + describe(*statement.value);
    return "{" + out + "}";
  }

  if (auto* parent = dynamic_cast<const ir::SingleChildNode*>(&node)) return head_of(*parent) + "(" + describe(*parent->child) + ")";

  auto& parent = dynamic_cast<const ir::MultipleChildrenNode&>(node);
  std::string children;
  for (auto& child : parent.children) children += (children.empty() ? "" : ", ") + describe(*child);
  return head_of(parent) + "(" + children + ")";
}

// すぐ終わる葉
struct Instant : SyncAction {
  NodeResult tick() override { return done(Status::Success); }
};

// If の条件にして畳む
std::string folded(const std::string& condition) {
  auto leaf = std::make_unique<ir::Constant>("leaf", Location(), Status::Success);
  std::unique_ptr<ir::Node> node =
      std::make_unique<ir::If>("If", Location(), script::parse_condition(condition, "t"), Status::Success, std::move(leaf));

  ScriptFoldOptimizer().optimize(node);
  return describe(*as<ir::If>(*node)->condition);
}

}  // namespace

int main() {
  ComponentRegistry registry;
  add_builtin_actions(registry);
  registry.add<Script>("S", ComponentCategory::Action);
  registry.add<Instant>("Q", ComponentCategory::SyncAction);
  registry.add<IsPositive>("IsPositive", ComponentCategory::Condition);
  Blackboard blackboard;

  // body を入口のツリー T にして解析し、最適化した木を返す。trees はほかのツリー
  auto optimize = [&](const std::string& body, const std::string& variables = "", const std::string& trees = "") {
    std::string xml = "<Kodama>" + trees + "<Tree id='T'>" + variables + body + "</Tree></Kodama>";
    ir::Tree tree = Analyzer(registry, {}, {}).analyze(xml::parse(xml, "t.xml"), "T");
    Optimizer(registry, blackboard).optimize(tree);
    return describe(*tree.root);
  };

  auto check = [&](const std::string& body, const std::string& expected, const std::string& variables = "", const std::string& trees = "") {
    const std::string actual = optimize(body, variables, trees);
    if (actual == expected) return;

    std::printf("FAIL %s\n  expected: %s\n  actual  : %s\n", body.c_str(), expected.c_str(), actual.c_str());
    failure_count++;
  };

  const std::string ab = "<Variable name='a' type='int'/><Variable name='b' type='int'/>";

  // 入れ子の平坦化: 同じ種類だけ
  {
    check("<Sequence><S/><Sequence><S/><Sequence><S/><S/></Sequence></Sequence></Sequence>", "Sequence(S, S, S, S)");
    check("<Fallback><S/><Fallback><S/><S/></Fallback></Fallback>", "Fallback(S, S, S)");
    check("<SequenceWithMemory><S/><SequenceWithMemory><S/><S/></SequenceWithMemory></SequenceWithMemory>", "SequenceWithMemory(S, S, S)");

    // 失敗したときの再開位置の扱いが違う
    check("<Sequence><S/><SequenceWithMemory><S/><S/></SequenceWithMemory></Sequence>", "Sequence(S, SequenceWithMemory(S, S))");
    check("<SequenceWithMemory><S/><Sequence><S/><S/></Sequence></SequenceWithMemory>", "SequenceWithMemory(S, Sequence(S, S))");
    check("<Sequence><S/><Fallback><S/><S/></Fallback></Sequence>", "Sequence(S, Fallback(S, S))");
  }

  // SubTree の展開でできた入れ子
  check(
      "<Sequence><SubTree id='Step'/><SubTree id='Step'/></Sequence>",
      "Sequence(S, S, S, S)",
      "",
      "<Tree id='Step'><Sequence><S/><S/></Sequence></Tree>");

  // 子が1つの制御ノード
  {
    check("<Sequence><Sequence><Fallback><S/></Fallback></Sequence></Sequence>", "S");
    check("<Parallel success_count='1' failure_count='1'><S/></Parallel>", "S");
    check("<ParallelAll><S/></ParallelAll>", "S");
    check("<Parallel success_count='-1' failure_count='-1'><S/></Parallel>", "S");
  }

  // Success / Failure の付け替えの合成
  {
    check("<Inverter><Inverter><S/></Inverter></Inverter>", "S");
    check("<Inverter><Inverter><Inverter><S/></Inverter></Inverter></Inverter>", "Inverter(S)");
    check("<Inverter><ForceSuccess><S/></ForceSuccess></Inverter>", "ForceFailure(S)");
    check("<ForceSuccess><Inverter><S/></Inverter></ForceSuccess>", "ForceSuccess(S)");
    check("<ForceFailure><ForceSuccess><S/></ForceSuccess></ForceFailure>", "ForceFailure(S)");

    // ほかのデコレータを挟むとまとめない
    check("<Inverter><Repeat cycles='2'><Inverter><S/></Inverter></Repeat></Inverter>", "Inverter(Repeat(Inverter(S)))");
  }

  // 結果をそのまま返すデコレータ
  {
    check("<Repeat cycles='1'><Retry attempts='1'><Delay milliseconds='0'><S/></Delay></Retry></Repeat>", "S");
    check("<Repeat cycles='2'><S/></Repeat>", "Repeat(S)");
    check("<Retry attempts='-1'><S/></Retry>", "Retry(S)");
    check("<Delay milliseconds='10'><S/></Delay>", "Delay(S)");
    check("<Timeout milliseconds='0'><S/></Timeout>", "Failure");
  }

  // If・While: 条件を畳み、リテラルになれば外す
  {
    check("<If if='true'><S/></If>", "S");
    check("<If if='1 &gt; 2'><S/></If>", "Success");
    check("<If if='!(1 &lt; 2)' else='Failure'><S/></If>", "Failure");
    check("<While if='2 * 3 == 6' loop_count='1'><S/></While>", "S");
    check("<While if='true' loop_count='2'><S/></While>", "Repeat(S)");
    check("<While if='true'><S/></While>", "Repeat(S)");
    check("<While if='false'><S/></While>", "Failure");
    check("<While if='false' else='Success'><S/></While>", "Success");
    check("<Sequence><While if='false' else='Success'><S/></While><S/></Sequence>", "S");
    check("<Fallback><If if='false' else='Failure'><S/></If><S/></Fallback>", "S");

    // 条件の中の定数も畳む。Condition の呼び出しは実行時に評価するので残す
    check("<If if='a &gt; 0 &amp;&amp; true'><S/></If>", "If[(a > 0)|Success](S)", ab);
    check("<While if='IsPositive(x: a) &amp;&amp; 1 &lt; 2'><S/></While>", "While[IsPositive(x: a)|Failure](S)", ab);
    check("<While if='IsPositive(x: -1) || 2 &gt; 1' loop_count='1'><S/></While>", "S");
    check("<If if='false &amp;&amp; IsPositive(x: a)' else='Failure'><S/></If>", "Failure", ab);

    // 条件を持つノードはまとめない（隣り合っても、Inverter で包んでも）
    check(
        "<Sequence><If if='a &gt; 0' else='Failure'><S/></If><If if='b &gt; 0' else='Failure'><S/></If></Sequence>",
        "Sequence(If[(a > 0)|Failure](S), If[(b > 0)|Failure](S))",
        ab);
    check("<Inverter><While if='a &gt; 0'><S/></While></Inverter>", "Inverter(While[(a > 0)|Failure](S))", ab);
    check("<Inverter><Inverter><If if='a &gt; 0'><S/></If></Inverter></Inverter>", "If[(a > 0)|Success](S)", ab);

    // 子も最適化する
    check("<While if='a &gt; 0'><Sequence><Inverter><Inverter><S/></Inverter></Inverter></Sequence></While>", "While[(a > 0)|Failure](S)", ab);
    check("<If if='a &gt; 0'><AlwaysFailure/></If>", "If[(a > 0)|Success](Failure)", ab);
  }

  // 定数の子
  {
    check("<Sequence><AlwaysSuccess/><S/><AlwaysSuccess/></Sequence>", "S");
    check("<Sequence><S/><AlwaysFailure/><S/></Sequence>", "Sequence(S, Failure)");
    check("<Fallback><S/><AlwaysSuccess/><S/></Fallback>", "Fallback(S, Success)");
    check("<Fallback><AlwaysFailure/><S/></Fallback>", "S");
    check("<Sequence><AlwaysSuccess/><If if='true'><AlwaysSuccess/></If></Sequence>", "Success");
    check("<Inverter><AlwaysSuccess/></Inverter>", "Failure");
    check("<ForceFailure><Inverter><AlwaysFailure/></Inverter></ForceFailure>", "Failure");

    // 止める定数の前でも、子を持つ If は残す
    check("<Sequence><S/><If if='a &gt; 0'><S/></If><AlwaysFailure/></Sequence>", "Sequence(S, If[(a > 0)|Success](S), Failure)", ab);

    // SequenceWithMemory は止める定数を再開位置として残す
    check("<SequenceWithMemory><S/><AlwaysFailure/><S/></SequenceWithMemory>", "SequenceWithMemory(S, Failure)");

    // Parallel の定数の子は結果の数に入るので残す
    check("<Parallel><AlwaysSuccess/><S/></Parallel>", "Parallel(Success, S)");
  }

  // AlwaysSuccess を登録し直したら、組み込みの意味では扱わない
  {
    ComponentRegistry overridden;
    add_builtin_actions(overridden);
    overridden.add<Script>("AlwaysSuccess", ComponentCategory::Action);

    std::string xml = "<Kodama><Tree id='T'><Sequence><AlwaysSuccess/><AlwaysFailure/></Sequence></Tree></Kodama>";
    ir::Tree tree = Analyzer(overridden, {}, {}).analyze(xml::parse(xml, "t.xml"), "T");
    Optimizer(overridden, blackboard).optimize(tree);
    CHECK(describe(*tree.root) == "Sequence(AlwaysSuccess, Failure)");
  }

  // SubTree にリテラルを渡すと、呼び出し先の条件が定数になる
  {
    const std::string step =
        "<Tree id='Step'><Variable name='enabled' type='bool'/>"
        "<If if='enabled' else='Failure'><S/></If></Tree>";

    check("<SubTree id='Step' enabled='true'/>", "S", "", step);
    check("<SubTree id='Step' enabled='false'/>", "Failure", "", step);
    check("<Sequence><SubTree id='Step' enabled='false'/><S/></Sequence>", "Failure", "", step);
    check("<SubTree id='Step' enabled='{on}'/>", "If[on|Failure](S)", "<Variable name='on' type='bool'/>", step);

    const std::string otherwise =
        "<Tree id='Step'><Variable name='enabled' type='bool'/>"
        "<While if='enabled' else='Success'><S/></While></Tree>";
    check("<SubTree id='Step' enabled='false'/>", "Success", "", otherwise);

    const std::string limit =
        "<Tree id='Step'><Variable name='x' type='int'/><Variable name='limit' type='int'/>"
        "<While if='x &lt; limit * 2'><S/></While></Tree>";
    check("<SubTree id='Step' x='{x}' limit='3'/>", "While[(x < 6)|Failure](S)", "<Variable name='x' type='int'/>", limit);

    // Condition の呼び出しの引数にも、リテラルとキーがそのまま渡る
    const std::string guard = "<Tree id='Guard'><If if='IsPositive(x: level)'><S/></If></Tree>";
    check("<SubTree id='Guard' level='3'/>", "If[IsPositive(x: '3')|Success](S)", "", guard);
    check("<SubTree id='Guard' level='{k}'/>", "If[IsPositive(x: k)|Success](S)", "", guard);
    check("<SubTree id='Guard'/>", "If[IsPositive(x: Guard#1/level)|Success](S)", "", guard);
  }

  // IfElse: 条件がリテラルになれば、選ばれる子だけを残す
  {
    const std::string branch =
        "<Tree id='Branch'><Variable name='enabled' type='bool'/>"
        "<IfElse if='enabled'><S/><Inverter><S/></Inverter></IfElse></Tree>";
    check("<SubTree id='Branch' enabled='true'/>", "S", "", branch);
    check("<SubTree id='Branch' enabled='false'/>", "Inverter(S)", "", branch);
    check("<SubTree id='Branch' enabled='{on}'/>", "IfElse[on](S, Inverter(S))", "<Variable name='on' type='bool'/>", branch);

    check("<IfElse if='true'><Sequence><S/></Sequence><S/></IfElse>", "S");

    // If は偽なら子を飛ばす（else の既定は Success）
    check("<Sequence><If if='1 &gt; 2'><S/></If><S/></Sequence>", "S");
    check("<If if='on'><S/></If>", "If[on|Success](S)", "<Variable name='on' type='bool'/>");
  }

  // Switch: 定数の case を畳む
  {
    const std::string modes =
        "<Tree id='Mode'><Variable name='mode' type='int'/>"
        "<Switch3 variable='{mode}' case_1='1' case_2='2' case_3='3'><S/><S/><S/><AlwaysFailure/></Switch3>"
        "</Tree>";

    check("<SubTree id='Mode' mode='2'/>", "S", "", modes);
    check("<SubTree id='Mode' mode='9'/>", "Failure", "", modes);
    check(
        "<SubTree id='Mode' mode='{m}'/>",
        "Switch[(m == '1'), (m == '2'), (m == '3')](S, S, S, Failure)",
        "<Variable name='m' type='int'/>",
        modes);

    // 定数でない case より前は残し、真の定数の case を default にする
    check(
        "<Switch2 variable='{a}' case_1='1' case_2='2'><S/><S/><AlwaysSuccess/></Switch2>",
        "Switch[(a == '1'), (a == '2')](S, S, Success)",
        ab);
  }

  // いくつもの書き換えが重なる例
  check(
      "<While if='battery &gt; 0.2 &amp;&amp; true'>"
      "<Sequence><If if='!docked' else='Failure'><Sequence><SubTree id='Move' enabled='true'/><SubTree id='Move' enabled='false'/></Sequence></If></Sequence>"
      "</While>",
      "While[(battery > 0.2f)|Failure](If[!docked|Failure](Sequence(S, Failure)))",
      "<Variable name='battery' type='float'/><Variable name='docked' type='bool'/>",
      "<Tree id='Move'><Variable name='enabled' type='bool'/>"
      "<Sequence><If if='enabled' else='Failure'><Inverter><Inverter><S/></Inverter></Inverter></If></Sequence></Tree>");

  // Sequence 系の中で隣り合う Script をまとめる
  {
    check("<Sequence><Script code='a := 1'/><Script code='b := 2'/><S/></Sequence>", "Sequence({a = 1; b = 2}, S)", ab);
    check("<SequenceWithMemory><S/><Script code='a := 1'/><Script code='b := a'/></SequenceWithMemory>",
          "SequenceWithMemory(S, {a = 1; b = a})", ab);

    // 全部が Script なら、まとめた1つになる
    check("<Sequence><Script code='a := 1'/><Script code='b := 2'/></Sequence>", "{a = 1; b = 2}", ab);

    // 間に別のノードがあればまとめない
    check("<Sequence><Script code='a := 1'/><S/><Script code='b := 2'/></Sequence>", "Sequence({a = 1}, S, {b = 2})", ab);

    // SubTree の展開と入れ子の平坦化のあとで隣り合ったものもまとめる
    check("<Sequence><Script code='a := 1'/><Sequence><Script code='b := 2'/><S/></Sequence></Sequence>", "Sequence({a = 1; b = 2}, S)", ab);

    // Fallback は最初の Script で止まるので文はまとめない。すぐ終わる子として SyncFallback にはなる
    check("<Fallback><Script code='a := 1'/><Script code='b := 2'/></Fallback>", "SyncFallback({a = 1}, {b = 2})", ab);
  }

  // すぐ終わる子（SyncAction・Script・定数）をまとめる
  {
    // 子が全部すぐ終わるなら、そのノードを置き換える
    check("<Sequence><Q/><Q/></Sequence>", "SyncSequence(Q, Q)");
    check("<Fallback><Q/><Q/></Fallback>", "SyncFallback(Q, Q)");
    check("<Sequence><Q/><Script code='a := 1'/><Q/></Sequence>", "SyncSequence(Q, {a = 1}, Q)", ab);

    // 2つ以上続くところだけ包む
    check(
        "<Sequence><Q/><Script code='a := 1'/><S/><Q/><S/><Q/><Q/></Sequence>",
        "Sequence(SyncSequence(Q, {a = 1}), S, Q, S, SyncSequence(Q, Q))",
        ab);
    check("<Fallback><S/><Q/><Q/></Fallback>", "Fallback(S, SyncFallback(Q, Q))");
    check("<Sequence><S/><AlwaysFailure/><S/></Sequence>", "Sequence(S, Failure)");

    // 子から先にまとめるので、入れ子もまとまる
    check("<Sequence><Q/><Fallback><Q/><Q/></Fallback><S/></Sequence>", "Sequence(SyncSequence(Q, SyncFallback(Q, Q)), S)");

    // デコレータの下はまとめるが、デコレータ自体はすぐ終わる子に数えない
    check("<Inverter><Sequence><Q/><Q/></Sequence></Inverter>", "Inverter(SyncSequence(Q, Q))");
    check("<Sequence><Inverter><Q/></Inverter><Q/></Sequence>", "Sequence(Inverter(Q), Q)");
    check("<While if='a &gt; 0'><Sequence><Q/><Q/></Sequence></While>", "While[(a > 0)|Failure](SyncSequence(Q, Q))", ab);

    // Sequence・Fallback 以外はまとめない
    check("<SequenceWithMemory><Q/><Q/></SequenceWithMemory>", "SequenceWithMemory(Q, Q)");
    check("<Parallel><Q/><Q/></Parallel>", "Parallel(Q, Q)");
  }

  // <Script> の右辺も畳む
  check("<Script code='a := 2 * 3 + 1; b := a + (4 / 0)'/>", "{a = 7; b = (a + 0)}", ab);

  // スクリプトの定数の畳み込み
  {
    CHECK(folded("1 + 2 * 3 == 7") == "true");
    CHECK(folded("7 / 2") == "3");
    CHECK(folded("7 % 0") == "0");
    CHECK(folded("1 + 0.5") == "1.5f");
    CHECK(folded("-(2) < 1") == "true");
    CHECK(folded("'a' == 'a'") == "true");
    CHECK(folded("true ? 1 : 2.5") == "1f");  // 枝の型が違えば float
    CHECK(folded("false ? 1 : 2") == "2");
    CHECK(folded("x > 0 && true") == "(x > 0)");
    CHECK(folded("x > 0 && false") == "false");
    CHECK(folded("false || x > 0") == "(x > 0)");
    CHECK(folded("x > 0 || true") == "true");
    CHECK(folded("!!(x > 0)") == "(x > 0)");
    CHECK(folded("!(1 > 2)") == "true");

    // 変数を含む部分は残す
    CHECK(folded("x + 1 * 2") == "(x + 2)");
    CHECK(folded("x ? 1 : 2") == "(x ? 1 : 2)");
  }

  // TreeBuilder: 既定で最適化し、set_optimization(false) で定義ファイルどおりに作る
  {
    const std::string xml =
        "<Kodama><Tree id='T'><Sequence><Inverter><Inverter><S/></Inverter></Inverter><Sequence><S/></Sequence></Sequence></Tree></Kodama>";

    TreeBuilder builder;
    builder.register_node<Script>("S");
    CHECK(builder.build({{xml}}, "T")->size() == 3);

    builder.set_optimization(false);
    CHECK(builder.build({{xml}}, "T")->size() == 6);
  }

  // TreeBuilder::dump_ir: Generator に渡す直前の木。最適化の有無に従う
  {
    const std::string xml =
        "<Kodama><Tree id='T'><Variable name='a' type='int' initial_value='1'/>"
        "<Sequence><Inverter><Inverter><While if='IsPositive(x: a) &amp;&amp; true' else='Success'><S/></While></Inverter></Inverter>"
        "<Script code='a += 2 * 3'/><IfElse if='a &gt; 0'><S/><AlwaysFailure/></IfElse></Sequence></Tree></Kodama>";

    TreeBuilder builder;
    builder.register_node<Script>("S");
    builder.register_condition<IsPositive>("IsPositive");

    const std::string optimized = builder.dump_ir({{xml, "t.xml"}}, "T");
    CHECK(has(optimized, "a: int = \"1\""));
    CHECK(has(optimized, "Sequence  \"Sequence\"  (t.xml:1:"));
    CHECK(has(optimized, "    While [IsPositive(x: a)] loop_count=-1 else=Success"));
    CHECK(has(optimized, "\n      Action S  \"S\""));
    CHECK(has(optimized, "Script { a += 6 }"));
    CHECK(has(optimized, "then [a > 0]: Action S"));
    CHECK(has(optimized, "else: Constant Failure"));
    CHECK(has(optimized, "slot_layout:\n  0 a: "));
    CHECK(optimized.find("Inverter") == std::string::npos);

    builder.set_optimization(false);
    const std::string original = builder.dump_ir({{xml, "t.xml"}}, "T");
    CHECK(has(original, "      Inverter"));
    CHECK(has(original, "[IsPositive(x: a) && true] loop_count=-1 else=Success"));
    CHECK(has(original, "Script { a += 2 * 3 }"));
    CHECK(has(original, "else: Action AlwaysFailure"));
  }

  // dump_ir: まとめたノードは元の名前と位置で出る。最適化しなければまとめない
  {
    const std::string xml = "<Kodama><Tree id='T'><Sequence><Q/><Q/></Sequence></Tree></Kodama>";

    TreeBuilder builder;
    builder.register_node<Instant>("Q");

    const std::string optimized = builder.dump_ir({{xml, "t.xml"}}, "T");
    CHECK(has(optimized, "SyncSequence  \"Sequence\"  (t.xml:1:"));
    CHECK(builder.build({{xml}}, "T")->size() == 3);

    builder.set_optimization(false);
    CHECK(builder.dump_ir({{xml, "t.xml"}}, "T").find("Sync") == std::string::npos);
  }

  return report();
}
