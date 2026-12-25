// ポートの誤りはすべてツリーの生成時（ほとんどは解析時）に見つかり、tick 中には起きないことを確かめる
#include "support/helpers.hpp"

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

  Status on_tick() override {
    out.set(*left + *right);
    return Status::Success;
  }
};

struct ReadPosition : Action {
  In<Position> position{this, "p"};

  Status on_tick() override { return position->value == 1.5 && position->y == -2 ? Status::Success : Status::Failure; }
};

struct ReadString : Action {
  In<std::string> text{this, "s"};

  Status on_tick() override { return *text == "hello world" ? Status::Success : Status::Failure; }
};

// 文字列から読めない型
struct Pose {
  double x = 0;
};

struct WritePose : Action {
  Out<Pose> pose{this, "pose"};

  Status on_tick() override {
    pose.set({3});
    return Status::Success;
  }
};

struct ReadPose : Action {
  In<Pose> pose{this, "pose"};

  Status on_tick() override { return pose->x == 3 ? Status::Success : Status::Failure; }
};

// コンストラクタの中で別の Component を作る。その Component のポートは、自分のポートに混ざらない
struct Positive : Condition {
  In<int> value{this, "value"};

  bool evaluate() override { return *value > 0; }
};

struct AddWithInner : Action {
  In<int> left{this, "a"};
  std::unique_ptr<Condition> inner = std::make_unique<Positive>();
  Out<int> out{this, "out"};

  Status on_tick() override {
    out.set(*left + 1);
    return Status::Success;
  }
};

// ポートをメンバでなくヒープに置いても、持ち主は自分なので宣言される
struct ReadFromHeap : Action {
  std::unique_ptr<In<int>> value = std::make_unique<In<int>>(this, "v");

  Status on_tick() override { return **value == 7 ? Status::Success : Status::Failure; }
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

      bool evaluate() override { return position->value * position->value + position->y * position->y <= *range * *range; }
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

  // ReadonlyUse / Use: XML に書かず、C++ で決めたキーに結びつく。{key} のポートと同じに解析・付け替えされる
  {
    struct CountUp : Action {
      ReadonlyUse<int> step{this, "step"};
      Use<int> count{this, "count"};

      Status on_tick() override {
        count.set(*count + *step);
        return Status::Success;
      }
    };
    struct ReadCount : Action {
      ReadonlyUse<int> count{this, "count"};
      Out<int> copy{this, "copy"};

      Status on_tick() override {
        copy.set(*count);
        return Status::Success;
      }
    };
    struct CountAbove : Condition {
      ReadonlyUse<int> count{this, "count"};
      In<int> limit{this, "limit"};

      bool evaluate() override { return *count > *limit; }
    };
    struct ReadCountAsDouble : Action {
      ReadonlyUse<double> count{this, "count"};

      Status on_tick() override { return Status::Success; }
    };
    fixture.builder.register_node<CountUp>("CountUp");
    fixture.builder.register_node<ReadCount>("ReadCount");
    fixture.builder.register_node<ReadCountAsDouble>("ReadCountAsDouble");
    fixture.builder.register_condition<CountAbove>("CountAbove");

    // 書いて、別のノード・Condition・スクリプトから読む。外からも名前で読める
    {
      auto blackboard = std::make_shared<Blackboard>();
      blackboard->set("step", 2);
      auto tree = fixture.build(
          "<Sequence><CountUp/><CountUp/><ReadCount copy='{c}'/>"
          "<If if='CountAbove(limit: 3) &amp;&amp; count == 4'><Script code='ok := true'/></If></Sequence>",
          blackboard);
      while (tree->tick() == Status::Running) {
      }
      CHECK(blackboard->get<int>("count") == 4);
      CHECK(blackboard->get<int>("c") == 4);
      CHECK(blackboard->get<bool>("ok"));
    }

    // 型の食い違いは、ほかのポート・Blackboard・<Variable> と同じく解析時に位置付きで見つかる
    {
      CHECK(has(error_of([&] { fixture.build("<Sequence><Add a='1' out='{count}'/><ReadCountAsDouble/></Sequence>"); }),
                "'count' is double here, but int in t.xml:1:32"));

      auto blackboard = std::make_shared<Blackboard>();
      blackboard->set("count", std::string("x"));
      CHECK(has(error_of([&] { fixture.build("<ReadCount copy='{c}'/>", blackboard); }), "t.xml:1:22: 'count' is int here, but string in the blackboard"));

      CHECK(has(error_of([&] { fixture.build("<ReadCount copy='{c}'/>", nullptr, "<Variable name='count' type='float'/>"); }),
                "<Variable count> is declared float, but it is int"));
    }

    // XML の属性では指せない
    CHECK(has(error_of([&] { fixture.build("<ReadCount count='{x}' copy='{c}'/>"); }), "<ReadCount> has no port 'count'"));

    // SubTree の中では {key} と同じく付け替わる
    {
      const std::string sub = "<Tree id='Sub'><Sequence><CountUp/><ReadCount copy='{copy}'/></Sequence></Tree>";
      auto run = [&](const std::string& call) {
        auto blackboard = std::make_shared<Blackboard>();
        auto tree = fixture.build_file("<Kodama><Tree id='Main'>" + call + "</Tree>" + sub + "</Kodama>", "Main", blackboard);
        while (tree->tick() == Status::Running) {
        }
        return blackboard;
      };

      // 引数で渡さなければ SubTree の中だけのキー
      auto local = run("<SubTree id='Sub' step='3' copy='{out}'/>");
      CHECK(!local->has("count") && local->get<int>("Sub#1/count") == 3 && local->get<int>("out") == 3);

      // 引数で呼び出し側のキーにつなぐ
      auto mapped = run("<SubTree id='Sub' step='3' count='{total}' copy='{out}'/>");
      CHECK(!mapped->has("count") && mapped->get<int>("total") == 3);

      // _autoremap なら同じ名前のキーにつながる
      auto autoremap = run("<Sequence><Script code='step := 5'/><SubTree id='Sub' _autoremap='true'/></Sequence>");
      CHECK(autoremap->get<int>("count") == 5 && autoremap->get<int>("copy") == 5);

      // 書くキーにリテラルは渡せない
      CHECK(has(error_of([&] { run("<SubTree id='Sub' step='3' count='1' copy='{out}'/>"); }), "cannot pass the literal '1' to key 'count' of tree 'Sub'"));
    }

    // '@' 付きは、どの深さの SubTree からでも根のキーを指す。引数で渡さなくてよい
    {
      struct RootCountUp : Action {
        ReadonlyUse<int> step{this, "@step"};
        Use<int> count{this, "@count"};

        Status on_tick() override {
          count.set(*count + *step);
          return Status::Success;
        }
      };
      struct RootCountAbove : Condition {
        ReadonlyUse<int> count{this, "@count"};

        bool evaluate() override { return *count > 0; }
      };
      struct RootCountAsDouble : Action {
        ReadonlyUse<double> count{this, "@count"};

        Status on_tick() override { return Status::Success; }
      };
      fixture.builder.register_node<RootCountUp>("RootCountUp");
      fixture.builder.register_condition<RootCountAbove>("RootCountAbove");
      fixture.builder.register_node<RootCountAsDouble>("RootCountAsDouble");

      const std::string trees =
          "<Tree id='Inner'><Sequence><RootCountUp/><If if='RootCountAbove()'><Script code='seen := true'/></If></Sequence></Tree>"
          "<Tree id='Outer'><SubTree id='Inner'/></Tree>";

      auto blackboard = std::make_shared<Blackboard>();
      blackboard->set("step", 2);
      auto tree = fixture.build_file(
          "<Kodama><Tree id='Main'><Sequence><RootCountUp/><SubTree id='Outer'/><ReadCount copy='{copy}'/></Sequence></Tree>" + trees + "</Kodama>",
          "Main", blackboard);
      while (tree->tick() == Status::Running) {
      }

      // 根の count を、根と2段下の SubTree が同じく使う。'@' の無いキー（seen）は付け替わる
      CHECK(blackboard->get<int>("count") == 4 && blackboard->get<int>("copy") == 4);
      CHECK(!blackboard->has("Outer#1/Inner#1/count") && !blackboard->has("Inner#1/count"));
      CHECK(blackboard->get<bool>("Outer#1/Inner#1/seen") && !blackboard->has("seen"));

      // 根のキーの型は、根のほかの使われ方・ほかの '@' と照らし合わせる
      CHECK(has(error_of([&] {
                  fixture.build_file("<Kodama><Tree id='Main'><Sequence><RootCountAsDouble/><SubTree id='Outer'/></Sequence></Tree>" + trees + "</Kodama>", "Main");
                }),
                "'@count' is int here, but double"));
      CHECK(has(error_of([&] {
                  fixture.build_file("<Kodama><Tree id='Main'><Sequence><Add a='1' out='{count}'/><SubTree id='Outer'/></Sequence></Tree>"
                                     "<Tree id='Outer'><RootCountAsDouble/></Tree></Kodama>", "Main");
                }),
                "'@count' is double here, but int"));
    }

    // 宣言の誤りは登録時に見つかる
    {
      struct TwiceKey : Action {
        ReadonlyUse<int> first{this, "k"};
        Use<int> second{this, "k"};

        Status on_tick() override { return Status::Success; }
      };
      struct BracedKey : Action {
        ReadonlyUse<int> value{this, "{k}"};

        Status on_tick() override { return Status::Success; }
      };
      struct RootKey : Action {
        ReadonlyUse<int> value{this, "@@k"};

        Status on_tick() override { return Status::Success; }
      };
      struct WritingCondition : Condition {
        Use<int> value{this, "k"};

        bool evaluate() override { return true; }
      };
      // 属性のポートと同じ名前のキーは別物なので、宣言できる
      struct SameNameAsPort : Action {
        In<int> port{this, "k"};
        Use<int> key{this, "k"};

        Status on_tick() override {
          key.set(*port + 1);
          return Status::Success;
        }
      };

      CHECK(has(error_of([&] { fixture.builder.register_node<TwiceKey>("TwiceKey"); }), "node type 'TwiceKey' declares key 'k' twice"));
      CHECK(has(error_of([&] { fixture.builder.register_node<BracedKey>("BracedKey"); }), "declares ReadonlyUse with an invalid key '{k}'"));
      CHECK(has(error_of([&] { fixture.builder.register_node<RootKey>("RootKey"); }), "declares ReadonlyUse with an invalid key '@@k'"));
      CHECK(has(error_of([&] { fixture.builder.register_condition<WritingCondition>("WritingCondition"); }),
                "condition 'WritingCondition' declares Use 'k', but conditions cannot write"));

      fixture.builder.register_node<SameNameAsPort>("SameNameAsPort");
      auto blackboard = std::make_shared<Blackboard>();
      auto tree = fixture.build("<SameNameAsPort k='41'/>", blackboard);
      CHECK(tree->tick() == Status::Success && blackboard->get<int>("k") == 42);
    }
  }

  return report();
}
