// ポート解決のエラーはすべて Tree のインスタンス化時に発生し、tick 中には発生しないことを確かめる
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
  In<int> left, right;
  Out<int> out;

  Add(Binder& binder) : left(binder.in<int>("a")), right(binder.in<int>("b", 0)), out(binder.out<int>("out")) {}

  Status tick(Context&) override {
    out.set(*left + *right);
    return Status::Success;
  }
};

struct ReadPosition : Leaf {
  In<Position> position;

  ReadPosition(Binder& binder) : position(binder.in<Position>("p")) {}

  Status tick(Context&) override { return position->value == 1.5 && position->y == -2 ? Status::Success : Status::Failure; }
};

struct ReadString : Leaf {
  In<std::string> text;

  ReadString(Binder& binder) : text(binder.in<std::string>("s")) {}

  Status tick(Context&) override { return *text == "hello world" ? Status::Success : Status::Failure; }
};

static std::unique_ptr<Tree> one_leaf(
    const Registry& registry,
    const std::string& type,
    Attributes attributes,
    std::shared_ptr<Blackboard> blackboard = std::make_shared<Blackboard>()) {
  TreeBuilder builder;
  builder.leaf(type, std::move(attributes));

  return std::make_unique<Tree>(builder.build(), registry, blackboard);
}

int main() {
  Registry registry;
  registry.add<Add>("Add");
  registry.add<ReadPosition>("ReadPosition");
  registry.add<ReadString>("ReadString");
  registry.add<IsPositive>("IsPositive");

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

    TreeBuilder builder;
    builder.begin(Kind::Sequence);
    builder.leaf("Add", { { "a", "{a}" }, { "b", "2" }, { "out", "{r}" } });
    builder.leaf("Add", { { "a", "{r}" }, { "out", "{r2}" } });  // b はデフォルトの 0
    builder.leaf("ReadPosition", { { "p", "1.5;-2" } });
    builder.leaf("ReadString", { { "s", "hello world" } });
    builder.end();

    Tree tree(builder.build(), registry, blackboard);
    CHECK(tree.tick() == Status::Success);
    CHECK(blackboard->get<int>("r") == 42);
    CHECK(blackboard->get<int>("r2") == 42);
  }

  // インスタンス化時のエラー。メッセージにノード名を含む
  {
    auto blackboard = std::make_shared<Blackboard>();
    blackboard->set("a", 1.0);

    CHECK_THROWS(one_leaf(registry, "Add", { { "a", "{a}" }, { "out", "{o}" } }, blackboard));  // double のスロットを int として読む
    CHECK_THROWS(one_leaf(registry, "Add", { { "a", "x1" }, { "out", "{o}" } }));               // 不正なリテラル
    CHECK_THROWS(one_leaf(registry, "Add", { { "out", "{o}" } }));                              // 入力がなくデフォルトもない
    CHECK_THROWS(one_leaf(registry, "Add", { { "a", "1" }, { "out", "o" } }));                  // 出力は {key} でなければならない
    CHECK_THROWS(one_leaf(registry, "Nope", {}));                                               // 未知の型

    try {
      TreeBuilder builder;
      builder.leaf("Add", { { "a", "x1" }, { "out", "{o}" } }, "my_add");
      Tree tree(builder.build(), registry);
      CHECK(false);
    } catch (const Error& error) {
      CHECK(std::string(error.what()).find("my_add") != std::string::npos);
    }
  }

  // 1つの定義から、別々のブラックボード上に2つのインスタンスを作る
  {
    TreeBuilder builder;
    builder.leaf("Add", { { "a", "{a}" }, { "b", "1" }, { "out", "{r}" } });
    auto definition = builder.build();

    auto first_blackboard = std::make_shared<Blackboard>();
    auto second_blackboard = std::make_shared<Blackboard>();
    first_blackboard->set("a", 10);
    second_blackboard->set("a", 20);

    Tree first_tree(definition, registry, first_blackboard);
    Tree second_tree(definition, registry, second_blackboard);
    first_tree.tick();
    second_tree.tick();

    CHECK(first_blackboard->get<int>("r") == 11 && second_blackboard->get<int>("r") == 21);
  }

  // ツリーを破棄すると、共有ブラックボードから watcher の登録が解除される
  {
    auto blackboard = std::make_shared<Blackboard>();
    blackboard->set("x", 1);

    {
      TreeBuilder builder;
      builder.begin(Kind::ReactiveSequence);
      builder.leaf("IsPositive", { { "x", "{x}" } });
      builder.leaf("IsPositive", { { "x", "1" } });
      builder.end();

      Tree tree(builder.build(), registry, blackboard);
      CHECK(blackboard->slot<int>("x")->watchers.size() == 1);
    }
    CHECK(blackboard->slot<int>("x")->watchers.empty());

    // 解放済みメモリに触れてはならない (ASan)
    blackboard->set("x", 2);
  }

  return report();
}
