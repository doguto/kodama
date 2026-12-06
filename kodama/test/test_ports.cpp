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

struct Add : Action {
  In<int> left{this, "a"};
  In<int> right{this, "b", 0};
  Out<int> out{this, "out"};

  Status on_tick(Context&) override {
    out.set(*left + *right);
    return Status::Success;
  }
};

struct ReadPosition : Action {
  In<Position> position{this, "p"};

  Status on_tick(Context&) override { return position->value == 1.5 && position->y == -2 ? Status::Success : Status::Failure; }
};

struct ReadString : Action {
  In<std::string> text{this, "s"};

  Status on_tick(Context&) override { return *text == "hello world" ? Status::Success : Status::Failure; }
};

// 文字列から読めない型
struct Pose {
  double x = 0;
};

struct WritePose : Action {
  Out<Pose> pose{this, "pose"};

  Status on_tick(Context&) override {
    pose.set({3});
    return Status::Success;
  }
};

struct ReadPose : Action {
  In<Pose> pose{this, "pose"};

  Status on_tick(Context&) override { return pose->x == 3 ? Status::Success : Status::Failure; }
};

// コンストラクタの中で別の Component を作る。その Component のポートは、自分のポートに混ざらない
struct Positive : Condition {
  In<int> value{this, "value"};

  bool evaluate(Context&) override { return *value > 0; }
};

struct AddWithInner : Action {
  In<int> left{this, "a"};
  std::unique_ptr<Condition> inner = std::make_unique<Positive>();
  Out<int> out{this, "out"};

  Status on_tick(Context&) override {
    out.set(*left + 1);
    return Status::Success;
  }
};

// ポートをメンバでなくヒープに置いても、持ち主は自分なので宣言される
struct ReadFromHeap : Action {
  std::unique_ptr<In<int>> value = std::make_unique<In<int>>(this, "v");

  Status on_tick(Context&) override { return **value == 7 ? Status::Success : Status::Failure; }
};

int main() {
  Fixture fixture;
  fixture.builder.register_node<AddWithInner>("AddWithInner");
  fixture.builder.register_node<ReadFromHeap>("ReadFromHeap");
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

    // Action は 1 tick に1つずつ進む
    for (int index = 0; index < 5; index++) CHECK(tree->tick() == Status::Running);
    CHECK(tree->tick() == Status::Success);
    CHECK(blackboard->get<int>("r") == 42);
    CHECK(blackboard->get<int>("r2") == 42);
  }

  // ポートの宣言は、作っているもの自身の分だけ集める
  {
    auto blackboard = std::make_shared<Blackboard>();
    auto tree = fixture.build("<Sequence><AddWithInner a='41' out='{r}'/><ReadFromHeap v='7'/></Sequence>", blackboard);
    CHECK(tree->tick() == Status::Running);
    CHECK(tree->tick() == Status::Success);
    CHECK(blackboard->get<int>("r") == 42);

    CHECK(has(error_of([&] { fixture.build("<AddWithInner a='1' value='2' out='{o}'/>"); }), "<AddWithInner> has no port 'value'"));

    // builder の外で作ったときは宣言を捨てる
    Add outside;
    (void)outside;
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
    CHECK(has(error_of([&] { fixture.build("<Sequence><WritePose pose='{p}'/><If if='p == 1'><S/></If></Sequence>"); }),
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

    CHECK(tree->tick() == Status::Running);
    CHECK(tree->tick() == Status::Success && blackboard->get<int>("s") == 5);
  }

  // Condition のポートも、呼び出しの引数で同じように結びつく。独自型のリテラルも読める
  {
    struct Near : Condition {
      In<Position> position{this, "p"};
      In<double> range{this, "range", 2.0};

      bool evaluate(Context&) override { return position->value * position->value + position->y * position->y <= *range * *range; }
    };
    fixture.builder.register_condition<Near>("Near");

    auto blackboard = std::make_shared<Blackboard>();
    blackboard->set("target", Position{1, 1});
    auto tree = fixture.build("<If if='Near(p: target) &amp;&amp; !Near(p: \"1.5;-2\", range: 1)' else='Failure'><S/></If>", blackboard);
    CHECK(tree->tick() == Status::Success);

    blackboard->set("target", Position{3, 0});
    tree->initialize();
    CHECK(tree->tick() == Status::Failure);

    CHECK(has(error_of([&] { fixture.build("<If if='Near(p: {target})'><S/></If>", blackboard); }), "t.xml:1:"));
    CHECK(has(error_of([&] { fixture.build("<If if='Near(range: 1)'><S/></If>", blackboard); }), "Near requires argument 'p'"));
    CHECK(has(error_of([&] { fixture.build("<If if='Near(p: pose)'><S/></If>", nullptr, "<Variable name='pose' type='int'/>"); }),
              "<Variable pose> is declared int, but it is Position"));
  }

  return report();
}
