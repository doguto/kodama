#include "kodama/script/check.hpp"

#include <charconv>
#include <cstdlib>

#include "kodama/core/status.hpp"

namespace kodama::script {

namespace {

bool parses_as(const std::string& s, Type t) {
  if (t == Type::String) return true;
  if (t == Type::Bool) return s == "true" || s == "false";
  if (t == Type::Int) {
    int64_t v;
    auto [p, ec] = std::from_chars(s.data(), s.data() + s.size(), v);
    return ec == std::errc() && p == s.data() + s.size();
  }
  if (t == Type::Double) {
    char* end = nullptr;
    std::strtod(s.c_str(), &end);
    return !s.empty() && end == s.c_str() + s.size();
  }
  return false;
}

struct Checker {
  const Env& env;
  const Code& code;
  bool strict;  // 型の誤りで例外を投げる
  bool final;   // 未定義の変数で例外を投げる

  [[noreturn]] void fail(Loc l, const std::string& msg) const {
    throw Error(code.file + ":" + std::to_string(l.line) + ":" + std::to_string(l.col) + ": " + msg);
  }
  Type bad(Loc l, const std::string& msg) const {
    if (strict) fail(l, msg);
    return Type::Unknown;
  }

  Type var(const std::string& name, Loc l) const {
    auto it = env.find(name);
    if (it != env.end() && it->second.type != Type::Unknown) return it->second.type;
    if (final) fail(l, "nothing defines '" + name + "' (declare it with <Var> if it is set from outside the tree)");
    return Type::Unknown;
  }

  Type of(const Expr& e) const {
    switch (e.op) {
      case Op::Lit: return e.lit;
      case Op::Var: return var(e.s, e.loc);
      case Op::Neg: {
        Type t = of(e.kids[0]);
        if (t == Type::Unknown || is_numeric(t)) return t;
        return bad(e.loc, std::string("cannot negate ") + type_name(t));
      }
      case Op::Not: {
        Type t = of(e.kids[0]);
        if (t != Type::Unknown && t != Type::Bool) return bad(e.loc, std::string("'!' needs bool, got ") + type_name(t));
        return Type::Bool;
      }
      case Op::Add: case Op::Sub: case Op::Mul: case Op::Div: case Op::Mod: {
        Type a = of(e.kids[0]), b = of(e.kids[1]);
        if ((a != Type::Unknown && !is_numeric(a)) || (b != Type::Unknown && !is_numeric(b)))
          return bad(e.loc, std::string("arithmetic on ") + type_name(a) + " and " + type_name(b));
        if (e.op == Op::Mod && (a == Type::Double || b == Type::Double)) return bad(e.loc, "'%' needs int operands");
        if (a == Type::Unknown || b == Type::Unknown) return Type::Unknown;
        return (a == Type::Double || b == Type::Double) ? Type::Double : Type::Int;
      }
      case Op::Lt: case Op::Le: case Op::Gt: case Op::Ge: {
        Type a = of(e.kids[0]), b = of(e.kids[1]);
        if ((a != Type::Unknown && !is_numeric(a)) || (b != Type::Unknown && !is_numeric(b)))
          bad(e.loc, std::string("cannot order ") + type_name(a) + " and " + type_name(b));
        return Type::Bool;
      }
      case Op::Eq: case Op::Ne: {
        if (e.kids[1].flex) {
          Type a = of(e.kids[0]);
          if (a != Type::Unknown && !parses_as(e.kids[1].s, a))
            bad(e.kids[1].loc, "case '" + e.kids[1].s + "' is not a " + type_name(a));
          return Type::Bool;
        }
        Type a = of(e.kids[0]), b = of(e.kids[1]);
        if (a != Type::Unknown && b != Type::Unknown && a != b && !(is_numeric(a) && is_numeric(b)))
          bad(e.loc, std::string("cannot compare ") + type_name(a) + " with " + type_name(b));
        return Type::Bool;
      }
      case Op::And: case Op::Or: {
        for (auto& k : e.kids) {
          Type t = of(k);
          if (t != Type::Unknown && t != Type::Bool)
            bad(k.loc, std::string(e.op == Op::And ? "'&&'" : "'||'") + " needs bool, got " + type_name(t));
        }
        return Type::Bool;
      }
      case Op::Cond: {
        Type c = of(e.kids[0]), a = of(e.kids[1]), b = of(e.kids[2]);
        if (c != Type::Unknown && c != Type::Bool) bad(e.kids[0].loc, std::string("condition must be bool, got ") + type_name(c));
        if (a == Type::Unknown || b == Type::Unknown) return Type::Unknown;
        if (a == b) return a;
        if (is_numeric(a) && is_numeric(b)) return Type::Double;
        return bad(e.loc, std::string("branches have different types: ") + type_name(a) + " and " + type_name(b));
      }
    }
    return Type::Unknown;
  }

  // 代入 st の検査。値の型を返す
  void assign(const Stmt& st) const {
    Type v = of(st.value);
    auto it = env.find(st.var);
    Type t = it == env.end() ? Type::Unknown : it->second.type;
    if (st.op == Assign::Set) {
      if (t == Type::Unknown) {
        if (final) var(st.var, st.loc);
        return;
      }
      if (v == Type::Unknown || v == t || (t == Type::Double && v == Type::Int)) return;
      bad(st.value.loc, std::string("cannot assign ") + type_name(v) + " to '" + st.var + "' (" + type_name(t) + ")");
      return;
    }
    if (t == Type::Unknown) {
      if (strict || final) var(st.var, st.loc);
      return;
    }
    if (!is_numeric(t)) {
      bad(st.loc, "'" + st.var + "' is " + type_name(t) + ", not a number");
      return;
    }
    if (v == Type::Unknown) return;
    if (!is_numeric(v) || (t == Type::Int && v == Type::Double))
      bad(st.value.loc, std::string("cannot apply ") + type_name(v) + " to '" + st.var + "' (" + type_name(t) + ")");
  }
};

}  // namespace

Type type_of(const Expr& e, const Env& env) {
  static const Code dummy;
  return Checker{env, dummy, false, false}.of(e);
}

void collect_vars(const Code& c, const std::function<void(const std::string&)>& f) {
  std::function<void(const Expr&)> walk = [&](const Expr& e) {
    if (e.op == Op::Var) f(e.s);
    for (auto& k : e.kids) walk(k);
  };
  if (c.condition) walk(c.cond);
  for (auto& st : c.stmts) {
    f(st.var);
    walk(st.value);
  }
}

void infer(const std::vector<const Code*>& codes, Env& env, bool final) {
  // 推論: 代入の右辺の型で左辺の型を決める。int <- double は double に広げる
  for (bool changed = true; changed;) {
    changed = false;
    for (const Code* c : codes) {
      Checker ck{env, *c, false, false};
      for (auto& st : c->stmts) {
        Type v = ck.of(st.value);
        if (v == Type::Unknown) continue;
        if (st.op != Assign::Set) {
          // x += 0.5 も int の x を double に広げる
          auto it = env.find(st.var);
          if (it != env.end() && !it->second.fixed && it->second.type == Type::Int && v == Type::Double) {
            it->second.type = Type::Double;
            changed = true;
          }
          continue;
        }
        VarInfo& vi = env[st.var];
        if (vi.fixed) continue;
        if (vi.type == Type::Unknown || (vi.type == Type::Int && v == Type::Double)) {
          vi.type = v;
          changed = true;
        }
      }
    }
  }
  // 検査
  for (const Code* c : codes) {
    Checker ck{env, *c, true, final};
    if (c->condition) {
      Type t = ck.of(c->cond);
      if (t != Type::Unknown && t != Type::Bool)
        ck.fail(c->cond.loc, std::string("condition must be bool, got ") + type_name(t));
    }
    for (auto& st : c->stmts) ck.assign(st);
  }
}

}  // namespace kodama::script
