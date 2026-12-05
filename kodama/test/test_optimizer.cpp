// 最適化（ノードの組み立て直しとスクリプトの定数の畳み込み）が作る木を確かめる。
// 最適化しても実行結果が変わらないことは test_reference_fuzz が確かめる
#include <cstdio>
#include <string>

#include "builder/analyzer/analyzer.hpp"
#include "builder/optimizer/optimizer.hpp"
#include "helpers.hpp"
#include "node/builtin.hpp"
#include "builder/optimizer/script_fold_optimizer.hpp"
#include "script/parser.hpp"

using namespace test;

namespace {

std::string describe(const script::Expression& expression) {
  using script::Operation;

  static const char* symbols[] = {"", "", "-", "!", "*", "/", "%", "+", "-", "<", "<=", ">", ">=", "==", "!=", "&&", "||"};
  const auto& children = expression.children;

  switch (expression.operation) {
    case Operation::Literal:
      switch (expression.literal_type) {
        case script::Type::Boolean: return expression.boolean ? "true" : "false";
        case script::Type::Integer: return std::to_string(expression.integer);
        case script::Type::Float: {
          char text[32];
          std::snprintf(text, sizeof text, "%g", expression.number);
          return std::string(text) + "f";
        }
        default: return "'" + expression.text + "'";
      }
    case Operation::Variable: return expression.text;
    case Operation::Negate:
    case Operation::Not: return symbols[(int)expression.operation] + describe(children[0]);
    case Operation::Conditional: return "(" + describe(children[0]) + " ? " + describe(children[1]) + " : " + describe(children[2]) + ")";
    default: return "(" + describe(children[0]) + " " + symbols[(int)expression.operation] + " " + describe(children[1]) + ")";
  }
}

// 木を "Sequence(S, [x > 0])" のような文字列にする。<Condition> は [条件]、<Script> は {代入}、定数は Success / Failure
std::string describe(const ir::Node& node) {
  if (auto* action = dynamic_cast<const ir::Action*>(&node)) return action->type;
  if (auto* constant = dynamic_cast<const ir::Constant*>(&node)) return constant->status == Status::Success ? "Success" : "Failure";

  if (auto* script = dynamic_cast<const ir::Script*>(&node)) {
    if (script->code->is_condition) return "[" + describe(script->code->condition) + "]";

    std::string out;
    for (auto& statement : script->code->statements) out += (out.empty() ? "" : "; ") + statement.variable + " = " + describe(statement.value);
    return "{" + out + "}";
  }

  if (auto* decorator = dynamic_cast<const ir::Decorator*>(&node)) {
    std::string head = kind_name(decorator->kind);
    if (decorator->kind == Kind::Precondition) head += "[" + describe(decorator->condition->condition) + "]";
    if (decorator->kind == Kind::CustomDecorator) head = decorator->type;
    return head + "(" + describe(*decorator->child) + ")";
  }

  auto& control = dynamic_cast<const ir::Control&>(node);
  std::string head = kind_name(control.kind);

  if (!control.cases.empty()) {
    head += "[";
    for (size_t index = 0; index < control.cases.size(); index++) head += (index ? ", " : "") + describe(control.cases[index]->condition);
    head += "]";
  }

  std::string out = head + "(";
  for (size_t index = 0; index < control.children.size(); index++) out += (index ? ", " : "") + describe(*control.children[index]);
  return out + ")";
}

std::string folded(const std::string& condition) {
  auto code = script::parse_condition(condition, "t");
  builder::ScriptFoldOptimizer().optimize(code);
  return describe(code->condition);
}

}  // namespace

int main() {
  NodeCatalog catalog;
  add_builtin_nodes(catalog);
  catalog.add<Script>("S");
  catalog.add<IsPositive>("IsPositive");
  Blackboard blackboard;

  // body を入口のツリー T にして解析し、最適化した木を返す。trees はほかのツリー
  auto optimize = [&](const std::string& body, const std::string& variables = "", const std::string& trees = "") {
    std::string xml = "<Kodama>" + trees + "<Tree id='T'>" + variables + body + "</Tree></Kodama>";
    ir::Tree tree = Analyzer(catalog, {}, {}).analyze(xml::parse(xml, "t.xml"), "T");
    Optimizer(catalog, blackboard).optimize(tree);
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
    check("<ReactiveSequence><S/><ReactiveSequence><S/><S/></ReactiveSequence></ReactiveSequence>", "ReactiveSequence(S, S, S)");
    check("<SequenceWithMemory><S/><SequenceWithMemory><S/><S/></SequenceWithMemory></SequenceWithMemory>", "SequenceWithMemory(S, S, S)");

    // 失敗したときの再開位置の扱いが違う
    check("<Sequence><S/><SequenceWithMemory><S/><S/></SequenceWithMemory></Sequence>", "Sequence(S, SequenceWithMemory(S, S))");
    check("<SequenceWithMemory><S/><Sequence><S/><S/></Sequence></SequenceWithMemory>", "SequenceWithMemory(S, Sequence(S, S))");
    check("<Sequence><S/><ReactiveSequence><S/><S/></ReactiveSequence></Sequence>", "Sequence(S, ReactiveSequence(S, S))");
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
    check("<ReactiveFallback><S/></ReactiveFallback>", "S");
    check("<Parallel success_count='1' failure_count='1'><S/></Parallel>", "S");
    check("<ParallelAll><S/></ParallelAll>", "S");

    // 閾値が 1 でなければ結果が変わる
    check("<Parallel success_count='2'><S/></Parallel>", "Parallel(S)");
    check("<ParallelAll max_failures='2'><S/></ParallelAll>", "ParallelAll(S)");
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

  // 隣り合う条件をまとめる
  {
    check("<Sequence><Condition if='a &gt; 0'/><Condition if='b &gt; 0'/><S/></Sequence>", "Sequence([((a > 0) && (b > 0))], S)", ab);
    check("<Fallback><Condition if='a &gt; 0'/><Condition if='b &gt; 0'/><S/></Fallback>", "Fallback([((a > 0) || (b > 0))], S)", ab);
    check(
        "<ReactiveSequence><Condition if='a &gt; 0'/><Condition if='b &gt; 0'/><S/></ReactiveSequence>",
        "ReactiveSequence([((a > 0) && (b > 0))], S)",
        ab);

    // 間に葉があればまとめない
    check(
        "<Sequence><Condition if='a &gt; 0'/><S/><Condition if='b &gt; 0'/></Sequence>",
        "Sequence([(a > 0)], S, [(b > 0)])",
        ab);

    // SequenceWithMemory は失敗した条件から再開する
    check(
        "<SequenceWithMemory><Condition if='a &gt; 0'/><Condition if='b &gt; 0'/></SequenceWithMemory>",
        "SequenceWithMemory([(a > 0)], [(b > 0)])",
        ab);

    // 平坦化してから隣り合う
    check(
        "<Sequence><Condition if='a &gt; 0'/><Sequence><Condition if='b &gt; 0'/><S/></Sequence></Sequence>",
        "Sequence([((a > 0) && (b > 0))], S)",
        ab);
  }

  // デコレータを条件に含める
  {
    check("<Inverter><Condition if='a &gt; 0'/></Inverter>", "[!(a > 0)]", ab);
    check("<Inverter><Inverter><Condition if='a &gt; 0'/></Inverter></Inverter>", "[(a > 0)]", ab);
    check("<ForceSuccess><Condition if='a &gt; 0'/></ForceSuccess>", "Success", ab);
    check("<Sequence><ForceFailure><Condition if='a &gt; 0'/></ForceFailure><S/></Sequence>", "Failure", ab);
  }

  // 定数の子
  {
    check("<Sequence><AlwaysSuccess/><S/><AlwaysSuccess/></Sequence>", "S");
    check("<Sequence><S/><AlwaysFailure/><S/></Sequence>", "Sequence(S, Failure)");
    check("<Fallback><S/><AlwaysSuccess/><S/></Fallback>", "Fallback(S, Success)");
    check("<Fallback><AlwaysFailure/><S/></Fallback>", "S");
    check("<Sequence><AlwaysSuccess/><Condition if='true'/></Sequence>", "Success");
    check("<Inverter><AlwaysSuccess/></Inverter>", "Failure");
    check("<ReactiveSequence><Condition if='1 &lt; 2'/><S/></ReactiveSequence>", "S");
    check("<Condition if='1 &lt; 2'/>", "Success");
    check("<ForceFailure><Inverter><AlwaysFailure/></Inverter></ForceFailure>", "Failure");

    // 止める定数の前の条件は結果を変えない
    check("<Sequence><S/><Condition if='a &gt; 0'/><AlwaysFailure/></Sequence>", "Sequence(S, Failure)", ab);
    check("<Fallback><Condition if='a &gt; 0'/><Condition if='b &gt; 0'/><AlwaysSuccess/></Fallback>", "Success", ab);
    check("<SequenceWithMemory><Condition if='a &gt; 0'/><AlwaysFailure/></SequenceWithMemory>", "SequenceWithMemory([(a > 0)], Failure)", ab);

    // SequenceWithMemory は止める定数を再開位置として残す
    check("<SequenceWithMemory><S/><AlwaysFailure/><S/></SequenceWithMemory>", "SequenceWithMemory(S, Failure)");

    // Parallel の定数の子は結果の数に入るので残す
    check("<Parallel><AlwaysSuccess/><S/></Parallel>", "Parallel(Success, S)");
  }

  // AlwaysSuccess を登録し直したら、組み込みの意味では扱わない
  {
    NodeCatalog overridden;
    add_builtin_nodes(overridden);
    overridden.add<Script>("AlwaysSuccess");

    std::string xml = "<Kodama><Tree id='T'><Sequence><AlwaysSuccess/><AlwaysFailure/></Sequence></Tree></Kodama>";
    ir::Tree tree = Analyzer(overridden, {}, {}).analyze(xml::parse(xml, "t.xml"), "T");
    Optimizer(overridden, blackboard).optimize(tree);
    CHECK(describe(*tree.root) == "Sequence(AlwaysSuccess, Failure)");
  }

  // SubTree にリテラルを渡すと、呼び出し先の条件が定数になる
  {
    const std::string step =
        "<Tree id='Step'><Variable name='enabled' type='bool'/>"
        "<Precondition if='enabled'><S/></Precondition></Tree>";

    check("<SubTree id='Step' enabled='true'/>", "S", "", step);
    check("<SubTree id='Step' enabled='false'/>", "Failure", "", step);
    check("<Sequence><SubTree id='Step' enabled='false'/><S/></Sequence>", "Failure", "", step);
    check("<SubTree id='Step' enabled='{on}'/>", "Precondition[on](S)", "<Variable name='on' type='bool'/>", step);

    const std::string otherwise =
        "<Tree id='Step'><Variable name='enabled' type='bool'/>"
        "<Precondition if='enabled' else='Success'><S/></Precondition></Tree>";
    check("<SubTree id='Step' enabled='false'/>", "Success", "", otherwise);

    const std::string limit =
        "<Tree id='Step'><Variable name='x' type='int'/><Variable name='limit' type='int'/>"
        "<Sequence><Condition if='x &lt; limit * 2'/><S/></Sequence></Tree>";
    check("<SubTree id='Step' x='{x}' limit='3'/>", "Sequence([(x < 6)], S)", "<Variable name='x' type='int'/>", limit);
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

    // If は偽なら子を飛ばす（else='Success' の Precondition）
    check("<Sequence><If if='1 &gt; 2'><S/></If><S/></Sequence>", "S");
    check("<If if='on'><S/></If>", "Precondition[on](S)", "<Variable name='on' type='bool'/>");
  }

  // Switch: 定数の case を畳む
  {
    const std::string modes =
        "<Tree id='Mode'><Variable name='mode' type='int'/>"
        "<Switch3 variable='{mode}' case_1='1' case_2='2' case_3='3'><S name='one'/><S name='two'/><S name='three'/><AlwaysFailure/></Switch3>"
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

  // docs/optimazation.md の例
  check(
      "<Sequence><Condition if='battery &gt; 0.2'/>"
      "<Sequence><Condition if='!docked'/><SubTree id='Move' enabled='true'/><SubTree id='Move' enabled='false'/></Sequence>"
      "</Sequence>",
      "Sequence([((battery > 0.2f) && !docked)], S, Failure)",
      "<Variable name='battery' type='float'/><Variable name='docked' type='bool'/>",
      "<Tree id='Move'><Variable name='enabled' type='bool'/>"
      "<Sequence><Precondition if='enabled'><Inverter><Inverter><S/></Inverter></Inverter></Precondition></Sequence></Tree>");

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
    CHECK(builder.build(xml, "T")->size() == 3);

    builder.set_optimization(false);
    CHECK(builder.build(xml, "T")->size() == 6);
  }

  // TreeBuilder::dump_ir: Generator に渡す直前の木。最適化の有無に従う
  {
    const std::string xml =
        "<Kodama><Tree id='T'><Variable name='a' type='int' initial_value='1'/>"
        "<Sequence name='main'><Inverter><Inverter><IsPositive x='{a}'/></Inverter></Inverter>"
        "<Script code='a += 2 * 3'/><IfElse if='a &gt; 0'><S/><AlwaysFailure/></IfElse></Sequence></Tree></Kodama>";

    TreeBuilder builder;
    builder.register_node<Script>("S");
    builder.register_node<IsPositive>("IsPositive");

    const std::string optimized = builder.dump_ir(xml, "T", nullptr, "t.xml");
    CHECK(has(optimized, "a: int = \"1\""));
    CHECK(has(optimized, "Sequence  \"main\"  (t.xml:1:"));
    CHECK(has(optimized, "    Action IsPositive x={a}"));
    CHECK(has(optimized, "Script { a += 6 }"));
    CHECK(has(optimized, "then [a > 0]: Action S"));
    CHECK(has(optimized, "else: Constant Failure"));
    CHECK(has(optimized, "slot_layout:\n  0 a: "));
    CHECK(optimized.find("Inverter") == std::string::npos);

    builder.set_optimization(false);
    const std::string original = builder.dump_ir(xml, "T", nullptr, "t.xml");
    CHECK(has(original, "      Inverter"));
    CHECK(has(original, "Script { a += 2 * 3 }"));
    CHECK(has(original, "else: Action AlwaysFailure"));
  }

  return report();
}
