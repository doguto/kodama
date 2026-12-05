// ポートの誤りはすべてツリーの生成時（ほとんどは解析時）に見つかり、tick 中には起きないことを確かめる
#include "helpers.hpp"

using namespace test;

struct Position {
  double value, y;
};

template <>
struct kodama::Parse<Position> {
  static Position from(std::string_view text) {
    auto comma = text.find(';');
    return { parse_value<double>(text.substr(0, comma)), parse_value<double>(text.substr(comma + 1)) };
  }
};

struct Add : Leaf {
  In<int> left{this, "a"};
  In<int> right{this, "b", 0};
  Out<int> out{this, "out"};

  Status tick(Context&) override {
    out.set(*left + *right);
    return Status::Success;
  }
};

struct ReadPosition : Leaf {
  In<Position> position{this, "p"};

  Status tick(Context&) override { return position->value == 1.5 && position->y == -2 ? Status::Success : Status::Failure; }
};

struct ReadString : Leaf {
  In<std::string> text{this, "s"};

  Status tick(Context&) override { return *text == "hello world" ? Status::Success : Status::Failure; }
};

// 文字列から読めない型
struct Pose {
  double x = 0;
};

struct WritePose : Leaf {
  Out<Pose> pose{this, "pose"};

  Status tick(Context&) override {
    pose.set({3});
    return Status::Success;
  }
};

struct ReadPose : Leaf {
  In<Pose> pose{this, "pose"};

  Status tick(Context&) override { return pose->x == 3 ? Status::Success : Status::Failure; }
};

int main() {
  Fixture fixture;
  fixture.builder.register_node<Add>("Add");
  fixture.builder.register_node<ReadPosition>("ReadPosition");
  fixture.builder.register_node<ReadString>("ReadString");
  fixture.builder.register_node<WritePose>("WritePose");
  fixture.builder.register_node<ReadPose>("ReadPose");

  // parse_value
  {
    CHECK(parse_value<int>("42") == 42);
    CHECK(parse_value<double>("-2.5") == -2.5);
    CHECK(parse_value<bool>("true") && !parse_value<bool>("0"));
    CHECK(parse_value<std::string>("a b") == "a b");
    CHECK_THROWS(parse_value<int>("4x"));
    CHECK_THROWS(parse_value<bool>("yes"));
  }

  // スロット: 型付き・バージョン付きで、同じキーなら同じスロット
  {
    Blackboard blackboard;
    blackboard.set("k", 1);

    auto* slot = blackboard.slot<int>("k");
    CHECK(slot == blackboard.slot<int>("k"));

    uint32_t version = slot->version;
    blackboard.set("k", 2);
    CHECK(slot->value == 2 && slot->version == version + 1);

    CHECK_THROWS(blackboard.slot<double>("k"));  // 型の不一致
    CHECK(blackboard.has("k") && !blackboard.has("nope"));
  }

  // リテラル / {key} / デフォルト値 / 出力 / 独自型
  {
    auto blackboard = std::make_shared<Blackboard>();
    blackboard->set("a", 40);

    auto tree = fixture.build(
        "<Sequence><Add a='{a}' b='2' out='{r}'/><Add a='{r}' out='{r2}'/>"
        "<ReadPosition p='1.5;-2'/><ReadString s='hello world'/><WritePose pose='{p}'/><ReadPose pose='{p}'/></Sequence>",
        blackboard);
    CHECK(tree->tick() == Status::Success);
    CHECK(blackboard->get<int>("r") == 42);
    CHECK(blackboard->get<int>("r2") == 42);
  }

  // ポートの誤りは解析時に位置付きで見つかる
  {
    auto blackboard = std::make_shared<Blackboard>();
    blackboard->set("a", 1.0);

    CHECK(has(error_of([&] { fixture.build("<Add a='{a}' out='{o}'/>", blackboard); }), "t.xml:1:22: 'a' is int here, but double in the blackboard"));
    CHECK(has(error_of([&] { fixture.build("<Add a='x1' out='{o}'/>"); }), "port 'a' of <Add>: cannot read 'x1' as int"));
    CHECK(has(error_of([&] { fixture.build("<Add out='{o}'/>"); }), "<Add> requires port 'a'"));
    CHECK(has(error_of([&] { fixture.build("<Add a='1' out='o'/>"); }), "port 'out' of <Add> is an output and needs a {key}"));
    CHECK(has(error_of([&] { fixture.build("<Add a='1' c='2' out='{o}'/>"); }), "<Add> has no port 'c'"));
    CHECK(has(error_of([&] { fixture.build("<Nope/>"); }), "t.xml:1:22: unknown node type 'Nope'"));
    CHECK(has(error_of([&] { fixture.build("<ReadPose pose='1'/>"); }), "which cannot be written as a literal"));

    // 同じキーを別の型で使う
    CHECK(has(error_of([&] { fixture.build("<Sequence><Add a='1' out='{k}'/><ReadString s='{k}'/></Sequence>"); }),
              "'k' is string here, but int in t.xml:1:32"));

    // <Variable> とポートの型の食い違い
    CHECK(has(error_of([&] { fixture.build("<Add a='{v}' out='{o}'/>", nullptr, "<Variable name='v' type='float'/>"); }),
              "t.xml:1:22: <Variable v> is declared float, but it is int in t.xml:1:55"));

    // スクリプトで扱えない型
    CHECK(has(error_of([&] { fixture.build("<Sequence><WritePose pose='{p}'/><Condition if='p == 1'/></Sequence>"); }),
              "'p' is Pose, which scripts cannot use"));
  }

  // 1つの定義ファイルから、別々のブラックボード上に2つのインスタンスを作る
  {
    const std::string body = "<Add a='{a}' b='1' out='{r}'/>";

    auto first_blackboard = std::make_shared<Blackboard>();
    auto second_blackboard = std::make_shared<Blackboard>();
    first_blackboard->set("a", 10);
    second_blackboard->set("a", 20);

    auto first_tree = fixture.build(body, first_blackboard);
    auto second_tree = fixture.build(body, second_blackboard);
    first_tree->tick();
    second_tree->tick();

    CHECK(first_blackboard->get<int>("r") == 11 && second_blackboard->get<int>("r") == 21);
  }

  // まだ無いキーは1つの領域にまとめて確保し、すでにあるキーはそのスロットを使う
  {
    auto blackboard = std::make_shared<Blackboard>();
    blackboard->set("a", 5);
    SlotBase* existing = blackboard->find("a");

    auto tree = fixture.build("<Sequence><Add a='{a}' out='{r}'/><Add a='{r}' out='{s}'/></Sequence>", blackboard);
    CHECK(blackboard->find("a") == existing);

    auto* r = reinterpret_cast<std::byte*>(blackboard->find("r"));
    auto* s = reinterpret_cast<std::byte*>(blackboard->find("s"));
    CHECK(s - r == (std::ptrdiff_t)sizeof(Slot<int>));

    CHECK(tree->tick() == Status::Success && blackboard->get<int>("s") == 5);
  }

  // ツリーを破棄すると、共有ブラックボードから watcher の登録が解除される
  {
    auto blackboard = std::make_shared<Blackboard>();
    blackboard->set("x", 1);

    {
      auto tree = fixture.build("<ReactiveSequence><IsPositive x='{x}'/><IsPositive x='1'/><S/></ReactiveSequence>", blackboard);
      CHECK(blackboard->slot<int>("x")->watchers.size() == 1);
    }
    CHECK(blackboard->slot<int>("x")->watchers.empty());

    // 解放済みメモリに触れてはならない (ASan)
    blackboard->set("x", 2);
  }

  // Blackboard を共有するとき、初期値は最初の build だけが入れ、後の build は上書きしない。
  // 初期値を入れたことは version に残り、既存のツリーのメモも正しく働く
  {
    auto blackboard = std::make_shared<Blackboard>();
    Fixture fixture;
    auto first = fixture.build("<ReactiveSequence><Condition if='x &gt; 0'/><S/></ReactiveSequence>", blackboard,
                               "<Variable name='x' type='int' initial_value='1'/>");
    fixture.scripts[0]->behavior = [] { return Status::Running; };
    CHECK(blackboard->find("x")->version != 0);
    CHECK(first->tick() == Status::Running);

    Fixture other_fixture;
    auto second = other_fixture.build("<Condition if='x &gt; 0'/>", blackboard, "<Variable name='x' type='int' initial_value='-1'/>");
    CHECK(blackboard->get<int64_t>("x") == 1);
    CHECK(first->tick() == Status::Running);
    CHECK(second->tick() == Status::Success);

    blackboard->set<int64_t>("x", -1);
    CHECK(first->tick() == Status::Failure);
    CHECK(fixture.scripts[0]->halts == 1);
  }

  return report();
}
