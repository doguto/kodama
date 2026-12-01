// Blackboard, slots and port resolution (all errors are raised when the Tree
// is instantiated, never during a tick).
#include "helpers.hpp"

using namespace test;

struct Pos { double x, y; };
template <>
struct kodama::Parse<Pos> {
  static Pos from(std::string_view s) {
    auto p = s.find(';');
    return { parse_value<double>(s.substr(0, p)), parse_value<double>(s.substr(p + 1)) };
  }
};

struct Add : Leaf {
  In<int> a, b2;
  Out<int> out;
  Add(Binder& b) : a(b.in<int>("a")), b2(b.in<int>("b", 0)), out(b.out<int>("out")) {}
  Status tick(Ctx&) override { out.set(*a + *b2); return Status::Success; }
};
struct ReadPos : Leaf {
  In<Pos> p;
  ReadPos(Binder& b) : p(b.in<Pos>("p")) {}
  Status tick(Ctx&) override { return p->x == 1.5 && p->y == -2 ? Status::Success : Status::Failure; }
};
struct ReadStr : Leaf {
  In<std::string> s;
  ReadStr(Binder& b) : s(b.in<std::string>("s")) {}
  Status tick(Ctx&) override { return *s == "hello world" ? Status::Success : Status::Failure; }
};

static std::unique_ptr<Tree> one_leaf(const Registry& R, const std::string& type, Attrs attrs,
                                      std::shared_ptr<Blackboard> bb = std::make_shared<Blackboard>()) {
  TreeBuilder b;
  b.leaf(type, std::move(attrs));
  return std::make_unique<Tree>(b.build(), R, bb);
}

int main() {
  Registry R;
  R.add<Add>("Add");
  R.add<ReadPos>("ReadPos");
  R.add<ReadStr>("ReadStr");
  R.add<IsPositive>("IsPositive");

  // parse_value
  {
    CHECK(parse_value<int>("42") == 42);
    CHECK(parse_value<double>("-2.5") == -2.5);
    CHECK(parse_value<bool>("true") && !parse_value<bool>("0"));
    CHECK(parse_value<std::string>("a b") == "a b");
    CHECK_THROWS(parse_value<int>("4x"));
    CHECK_THROWS(parse_value<bool>("yes"));
  }
  // slots: typed, versioned, same key -> same slot
  {
    Blackboard bb;
    bb.set("k", 1);
    auto* s = bb.slot<int>("k");
    CHECK(s == bb.slot<int>("k"));
    uint32_t v = s->version;
    bb.set("k", 2);
    CHECK(s->value == 2 && s->version == v + 1);
    CHECK_THROWS(bb.slot<double>("k"));  // type mismatch
    CHECK(bb.has("k") && !bb.has("nope"));
  }
  // literal / {key} / default / output / custom type
  {
    auto bb = std::make_shared<Blackboard>();
    bb->set("a", 40);
    TreeBuilder b;
    b.begin(Kind::Sequence);
    b.leaf("Add", { { "a", "{a}" }, { "b", "2" }, { "out", "{r}" } });
    b.leaf("Add", { { "a", "{r}" }, { "out", "{r2}" } });  // b defaults to 0
    b.leaf("ReadPos", { { "p", "1.5;-2" } });
    b.leaf("ReadStr", { { "s", "hello world" } });
    b.end();
    Tree t(b.build(), R, bb);
    CHECK(t.tick() == Status::Success);
    CHECK(bb->get<int>("r") == 42);
    CHECK(bb->get<int>("r2") == 42);
  }
  // errors at instantiation, with the node name in the message
  {
    auto bb = std::make_shared<Blackboard>();
    bb->set("a", 1.0);
    CHECK_THROWS(one_leaf(R, "Add", { { "a", "{a}" }, { "out", "{o}" } }, bb));  // double slot read as int
    CHECK_THROWS(one_leaf(R, "Add", { { "a", "x1" }, { "out", "{o}" } }));        // bad literal
    CHECK_THROWS(one_leaf(R, "Add", { { "out", "{o}" } }));                       // missing input, no default
    CHECK_THROWS(one_leaf(R, "Add", { { "a", "1" }, { "out", "o" } }));           // output must be {key}
    CHECK_THROWS(one_leaf(R, "Nope", {}));                                        // unknown type
    try {
      TreeBuilder b;
      b.leaf("Add", { { "a", "x1" }, { "out", "{o}" } }, "my_add");
      Tree t(b.build(), R);
      CHECK(false);
    } catch (const Error& e) {
      CHECK(std::string(e.what()).find("my_add") != std::string::npos);
    }
  }
  // one definition, two instances on separate blackboards
  {
    TreeBuilder b;
    b.leaf("Add", { { "a", "{a}" }, { "b", "1" }, { "out", "{r}" } });
    auto def = b.build();
    auto bb1 = std::make_shared<Blackboard>(), bb2 = std::make_shared<Blackboard>();
    bb1->set("a", 10);
    bb2->set("a", 20);
    Tree t1(def, R, bb1), t2(def, R, bb2);
    t1.tick();
    t2.tick();
    CHECK(bb1->get<int>("r") == 11 && bb2->get<int>("r") == 21);
  }
  // destroying a tree unregisters its watchers from a shared blackboard
  {
    auto bb = std::make_shared<Blackboard>();
    bb->set("x", 1);
    {
      TreeBuilder b;
      b.begin(Kind::ReactiveSequence);
      b.leaf("IsPositive", { { "x", "{x}" } });
      b.leaf("IsPositive", { { "x", "1" } });
      b.end();
      Tree t(b.build(), R, bb);
      CHECK(bb->slot<int>("x")->watchers.size() == 1);
    }
    CHECK(bb->slot<int>("x")->watchers.empty());
    bb->set("x", 2);  // must not touch freed memory (ASan)
  }
  return report();
}
