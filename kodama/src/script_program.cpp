#include "kodama/script/program.hpp"

#include <cstdlib>
#include <string>
#include <typeinfo>

namespace kodama::script {

SlotKind slot_kind(const SlotBase& s) {
  const std::type_info& t = *s.type;
  if (t == typeid(bool)) return SlotKind::Bool;
  if (t == typeid(int32_t)) return SlotKind::I32;
  if (t == typeid(int64_t)) return SlotKind::I64;
  if (t == typeid(uint32_t)) return SlotKind::U32;
  if (t == typeid(double)) return SlotKind::Double;
  if (t == typeid(float)) return SlotKind::Float;
  if (t == typeid(std::string)) return SlotKind::String;
  return SlotKind::None;
}

Type type_of(SlotKind k) {
  switch (k) {
    case SlotKind::Bool: return Type::Bool;
    case SlotKind::I32: case SlotKind::I64: case SlotKind::U32: return Type::Int;
    case SlotKind::Double: case SlotKind::Float: return Type::Double;
    case SlotKind::String: return Type::String;
    case SlotKind::None: return Type::Unknown;
  }
  return Type::Unknown;
}

namespace {
enum OpCode : uint8_t {
  ConstI, ConstD, ConstB, ConstS, Load, Store, I2D, I2D2,
  NegI, NegD, Not,
  AddI, SubI, MulI, DivI, ModI, AddD, SubD, MulD, DivD,
  CmpI, CmpD, EqB, NeB, EqS, NeS,
  JfKeep, JtKeep, JfPop, Jmp, Pop,
};
enum Cmp : uint8_t { CLt, CLe, CGt, CGe, CEq, CNe };
}  // namespace

struct Compiler {
  Program& p;
  const Env& env;
  Blackboard& bb;
  int depth = 0, max_depth = 0;

  void push() { max_depth = std::max(max_depth, ++depth); }
  Program::Ins& emit(uint8_t op) {
    p.code_.emplace_back();
    p.code_.back().op = op;
    return p.code_.back();
  }
  SlotBase* slot(const std::string& name) { return bb.find(name); }

  void conv(Type from, Type to) {
    if (from == Type::Int && to == Type::Double) emit(I2D);
  }

  Type expr(const Expr& e) {
    switch (e.op) {
      case Op::Lit: {
        auto& in = emit(e.lit == Type::Int ? ConstI : e.lit == Type::Double ? ConstD : e.lit == Type::Bool ? ConstB : ConstS);
        if (e.lit == Type::Int) in.i = e.i;
        else if (e.lit == Type::Double) in.d = e.d;
        else if (e.lit == Type::Bool) in.i = e.b;
        else {
          in.a = static_cast<int32_t>(p.strs_.size());
          p.strs_.push_back(e.s);
        }
        push();
        return e.lit;
      }
      case Op::Var: {
        SlotBase* s = slot(e.s);
        auto& in = emit(Load);
        in.slot = s;
        in.k = static_cast<uint8_t>(slot_kind(*s));
        bool seen = false;
        for (auto* r : p.reads_) seen |= r == s;
        if (!seen) p.reads_.push_back(s);
        push();
        return type_of(slot_kind(*s));
      }
      case Op::Neg: {
        Type t = expr(e.kids[0]);
        emit(t == Type::Int ? NegI : NegD);
        return t;
      }
      case Op::Not: expr(e.kids[0]); emit(Not); return Type::Bool;
      case Op::Add: case Op::Sub: case Op::Mul: case Op::Div: case Op::Mod: {
        Type r = type_of(e, env);
        conv(expr(e.kids[0]), r);
        conv(expr(e.kids[1]), r);
        depth--;
        static const uint8_t ints[] = {MulI, DivI, ModI, AddI, SubI};
        static const uint8_t dbls[] = {MulD, DivD, ModI, AddD, SubD};
        int k = static_cast<int>(e.op) - static_cast<int>(Op::Mul);
        emit(r == Type::Int ? ints[k] : dbls[k]);
        return r;
      }
      case Op::Lt: case Op::Le: case Op::Gt: case Op::Ge: case Op::Eq: case Op::Ne: {
        Type a = type_of(e.kids[0], env), b = type_of(e.kids[1], env);
        if (e.kids[1].flex) {  // case の値を変数の型の定数にする（検査済み）
          Expr lit = e.kids[1];
          lit.flex = false;
          lit.lit = b = a;
          if (a == Type::Int) lit.i = std::strtoll(lit.s.c_str(), nullptr, 10);
          else if (a == Type::Double) lit.d = std::strtod(lit.s.c_str(), nullptr);
          else if (a == Type::Bool) lit.b = lit.s == "true";
          Expr cmp = e;
          cmp.kids[1] = std::move(lit);
          return expr(cmp);
        }
        Type c = (is_numeric(a) && is_numeric(b)) ? ((a == Type::Double || b == Type::Double) ? Type::Double : Type::Int) : a;
        conv(expr(e.kids[0]), c);
        conv(expr(e.kids[1]), c);
        depth--;
        static const uint8_t cmp[] = {CLt, CLe, CGt, CGe, CEq, CNe};
        uint8_t k = cmp[static_cast<int>(e.op) - static_cast<int>(Op::Lt)];
        if (c == Type::Int) emit(CmpI).k = k;
        else if (c == Type::Double) emit(CmpD).k = k;
        else if (c == Type::Bool) emit(k == CEq ? EqB : NeB);
        else emit(k == CEq ? EqS : NeS);
        return Type::Bool;
      }
      case Op::And: case Op::Or: {
        expr(e.kids[0]);
        size_t j = p.code_.size();
        emit(e.op == Op::And ? JfKeep : JtKeep);
        emit(Pop);
        depth--;
        expr(e.kids[1]);
        p.code_[j].a = static_cast<int32_t>(p.code_.size());
        return Type::Bool;
      }
      case Op::Cond: {
        Type r = type_of(e, env);
        expr(e.kids[0]);
        size_t jf = p.code_.size();
        emit(JfPop);
        depth--;
        conv(expr(e.kids[1]), r);
        size_t jend = p.code_.size();
        emit(Jmp);
        depth--;
        p.code_[jf].a = static_cast<int32_t>(p.code_.size());
        conv(expr(e.kids[2]), r);
        p.code_[jend].a = static_cast<int32_t>(p.code_.size());
        return r;
      }
    }
    return Type::Unknown;
  }

  void stmt(const Stmt& st) {
    SlotBase* s = slot(st.var);
    SlotKind k = slot_kind(*s);
    Type t = type_of(k);
    if (st.op == Assign::Set) {
      conv(expr(st.value), t);
    } else {
      auto& ld = emit(Load);
      ld.slot = s;
      ld.k = static_cast<uint8_t>(k);
      push();
      conv(expr(st.value), t);
      depth--;
      static const uint8_t ints[] = {0, AddI, SubI, MulI, DivI};
      static const uint8_t dbls[] = {0, AddD, SubD, MulD, DivD};
      emit(t == Type::Int ? ints[static_cast<int>(st.op)] : dbls[static_cast<int>(st.op)]);
    }
    auto& sto = emit(Store);
    sto.slot = s;
    sto.k = static_cast<uint8_t>(k);
    depth--;
  }
};

Program Program::compile(const Code& code, const Env& env, Blackboard& bb) {
  Program p;
  Compiler c{p, env, bb};
  if (code.condition) c.expr(code.cond);
  for (auto& st : code.stmts) c.stmt(st);
  p.stack_.resize(static_cast<size_t>(c.max_depth) + 1);
  return p;
}

bool Program::test() {
  exec();
  return stack_[0].b;
}
void Program::run() { exec(); }

namespace {
template <class T>
T& val(SlotBase* s) {
  return static_cast<Slot<T>*>(s)->value;
}
template <class T, class V>
void store(SlotBase* s, V v) {
  T& dst = val<T>(s);
  T nv = static_cast<T>(v);
  if (dst != nv) {
    dst = nv;
    s->bump();
  }
}
template <class T>
bool cmp(uint8_t k, T a, T b) {
  switch (k) {
    case CLt: return a < b;
    case CLe: return a <= b;
    case CGt: return a > b;
    case CGe: return a >= b;
    case CEq: return a == b;
    default: return a != b;
  }
}
}  // namespace

void Program::exec() {
  Val* sp = stack_.data();  // 次に積む位置
  const Ins* code = code_.data();
  const size_t n = code_.size();
  for (size_t pc = 0; pc < n; pc++) {
    const Ins& in = code[pc];
    switch (in.op) {
      case ConstI: (sp++)->i = in.i; break;
      case ConstD: (sp++)->d = in.d; break;
      case ConstB: (sp++)->b = in.i != 0; break;
      case ConstS: (sp++)->s = &strs_[static_cast<size_t>(in.a)]; break;
      case Load:
        switch (static_cast<SlotKind>(in.k)) {
          case SlotKind::Bool: sp->b = val<bool>(in.slot); break;
          case SlotKind::I32: sp->i = val<int32_t>(in.slot); break;
          case SlotKind::I64: sp->i = val<int64_t>(in.slot); break;
          case SlotKind::U32: sp->i = val<uint32_t>(in.slot); break;
          case SlotKind::Double: sp->d = val<double>(in.slot); break;
          case SlotKind::Float: sp->d = val<float>(in.slot); break;
          case SlotKind::String: sp->s = &val<std::string>(in.slot); break;
          case SlotKind::None: break;
        }
        sp++;
        break;
      case Store: {
        const Val v = *--sp;
        switch (static_cast<SlotKind>(in.k)) {
          case SlotKind::Bool: store<bool>(in.slot, v.b); break;
          case SlotKind::I32: store<int32_t>(in.slot, v.i); break;
          case SlotKind::I64: store<int64_t>(in.slot, v.i); break;
          case SlotKind::U32: store<uint32_t>(in.slot, v.i); break;
          case SlotKind::Double: store<double>(in.slot, v.d); break;
          case SlotKind::Float: store<float>(in.slot, v.d); break;
          case SlotKind::String: store<std::string>(in.slot, *v.s); break;
          case SlotKind::None: break;
        }
        break;
      }
      case I2D: sp[-1].d = static_cast<double>(sp[-1].i); break;
      case I2D2: sp[-2].d = static_cast<double>(sp[-2].i); break;
      case NegI: sp[-1].i = -sp[-1].i; break;
      case NegD: sp[-1].d = -sp[-1].d; break;
      case Not: sp[-1].b = !sp[-1].b; break;
      case AddI: sp--; sp[-1].i += sp->i; break;
      case SubI: sp--; sp[-1].i -= sp->i; break;
      case MulI: sp--; sp[-1].i *= sp->i; break;
      case DivI: sp--; sp[-1].i = sp->i ? sp[-1].i / sp->i : 0; break;  // 0 除算は 0
      case ModI: sp--; sp[-1].i = sp->i ? sp[-1].i % sp->i : 0; break;
      case AddD: sp--; sp[-1].d += sp->d; break;
      case SubD: sp--; sp[-1].d -= sp->d; break;
      case MulD: sp--; sp[-1].d *= sp->d; break;
      case DivD: sp--; sp[-1].d /= sp->d; break;
      case CmpI: sp--; sp[-1].b = cmp(in.k, sp[-1].i, sp->i); break;
      case CmpD: sp--; sp[-1].b = cmp(in.k, sp[-1].d, sp->d); break;
      case EqB: sp--; sp[-1].b = sp[-1].b == sp->b; break;
      case NeB: sp--; sp[-1].b = sp[-1].b != sp->b; break;
      case EqS: sp--; sp[-1].b = *sp[-1].s == *sp->s; break;
      case NeS: sp--; sp[-1].b = *sp[-1].s != *sp->s; break;
      case JfKeep: if (!sp[-1].b) pc = static_cast<size_t>(in.a) - 1; break;
      case JtKeep: if (sp[-1].b) pc = static_cast<size_t>(in.a) - 1; break;
      case JfPop: if (!(--sp)->b) pc = static_cast<size_t>(in.a) - 1; break;
      case Jmp: pc = static_cast<size_t>(in.a) - 1; break;
      case Pop: sp--; break;
    }
  }
}

}  // namespace kodama::script
