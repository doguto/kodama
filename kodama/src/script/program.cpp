#include "script/program.hpp"

#include <cstdlib>
#include <string>
#include <typeinfo>

namespace kodama::script {

SlotKind slot_kind(const SlotBase& slot) { return slot_kind(*slot.type); }

SlotKind slot_kind(const SlotType& slot_type) {
  const std::type_info& type = *slot_type.type;

  if (type == typeid(bool)) return SlotKind::Boolean;
  if (type == typeid(int32_t)) return SlotKind::Integer32;
  if (type == typeid(int64_t)) return SlotKind::Integer64;
  if (type == typeid(uint32_t)) return SlotKind::UnsignedInteger32;
  if (type == typeid(double)) return SlotKind::Double;
  if (type == typeid(float)) return SlotKind::Float;
  if (type == typeid(std::string)) return SlotKind::String;

  return SlotKind::None;
}

Type type_of(SlotKind kind) {
  switch (kind) {
    case SlotKind::Boolean:
      return Type::Boolean;

    case SlotKind::Integer32:
    case SlotKind::Integer64:
    case SlotKind::UnsignedInteger32:
      return Type::Integer;

    case SlotKind::Double:
    case SlotKind::Float:
      return Type::Float;

    case SlotKind::String:
      return Type::String;

    case SlotKind::None:
      return Type::Unknown;
  }
  return Type::Unknown;
}

namespace {

enum OperationCode : uint8_t {
  ConstantInteger,
  ConstantDouble,
  ConstantBoolean,
  ConstantString,
  Load,
  Store,
  IntegerToDouble,
  SecondIntegerToDouble,

  NegateInteger,
  NegateDouble,
  Not,

  AddInteger,
  SubtractInteger,
  MultiplyInteger,
  DivideInteger,
  ModuloInteger,
  AddDouble,
  SubtractDouble,
  MultiplyDouble,
  DivideDouble,

  CompareInteger,
  CompareDouble,
  EqualBoolean,
  NotEqualBoolean,
  EqualString,
  NotEqualString,

  JumpIfFalseKeep,
  JumpIfTrueKeep,
  JumpIfFalsePop,
  Jump,
  Pop,
};

enum Comparison : uint8_t { CompareLess, CompareLessEqual, CompareGreater, CompareGreaterEqual, CompareEqual, CompareNotEqual };

uint8_t constant_operation(Type type) {
  switch (type) {
    case Type::Integer: return ConstantInteger;
    case Type::Float: return ConstantDouble;
    case Type::Boolean: return ConstantBoolean;
    default: return ConstantString;
  }
}

}  // namespace

struct Compiler {
  Program& program;
  const Environment& environment;
  Blackboard& blackboard;
  int depth = 0, max_depth = 0;

  void push() { max_depth = std::max(max_depth, ++depth); }

  Program::Instruction& emit(uint8_t operation) {
    program.code_.emplace_back();
    program.code_.back().operation = operation;
    return program.code_.back();
  }

  SlotBase* slot(const std::string& name) { return blackboard.find(name); }

  void convert(Type from, Type to) {
    if (from == Type::Integer && to == Type::Float) emit(IntegerToDouble);
  }

  Type expression(const Expression& node) {
    switch (node.operation) {
      case Operation::Literal: {
        auto& instruction = emit(constant_operation(node.literal_type));

        if (node.literal_type == Type::Integer) {
          instruction.integer = node.integer;
        } else if (node.literal_type == Type::Float) {
          instruction.number = node.number;
        } else if (node.literal_type == Type::Boolean) {
          instruction.integer = node.boolean;
        } else {
          instruction.operand = static_cast<int32_t>(program.strings_.size());
          program.strings_.push_back(node.text);
        }

        push();
        return node.literal_type;
      }

      case Operation::Variable: {
        SlotBase* variable_slot = slot(node.text);
        auto& instruction = emit(Load);
        instruction.slot = variable_slot;
        instruction.kind = static_cast<uint8_t>(slot_kind(*variable_slot));

        bool seen = false;
        for (auto* read : program.reads_) seen |= read == variable_slot;
        if (!seen) program.reads_.push_back(variable_slot);

        push();
        return type_of(slot_kind(*variable_slot));
      }

      case Operation::Negate: {
        Type operand_type = expression(node.children[0]);
        emit(operand_type == Type::Integer ? NegateInteger : NegateDouble);
        return operand_type;
      }

      case Operation::Not:
        expression(node.children[0]);
        emit(Not);
        return Type::Boolean;

      case Operation::Add:
      case Operation::Subtract:
      case Operation::Multiply:
      case Operation::Divide:
      case Operation::Modulo: {
        Type result_type = type_of(node, environment);
        convert(expression(node.children[0]), result_type);
        convert(expression(node.children[1]), result_type);
        depth--;

        // Operation の並び（Multiply から）に合わせた表
        static const uint8_t integer_operations[] = {MultiplyInteger, DivideInteger, ModuloInteger, AddInteger, SubtractInteger};
        static const uint8_t double_operations[] = {MultiplyDouble, DivideDouble, ModuloInteger, AddDouble, SubtractDouble};
        int index = static_cast<int>(node.operation) - static_cast<int>(Operation::Multiply);

        emit(result_type == Type::Integer ? integer_operations[index] : double_operations[index]);
        return result_type;
      }

      case Operation::Less:
      case Operation::LessEqual:
      case Operation::Greater:
      case Operation::GreaterEqual:
      case Operation::Equal:
      case Operation::NotEqual: {
        Type left = type_of(node.children[0], environment);
        Type right = type_of(node.children[1], environment);

        // case の値を変数の型の定数にする（型は検査済み）
        if (node.children[1].flexible) {
          Expression literal = node.children[1];
          literal.flexible = false;
          literal.literal_type = right = left;

          if (left == Type::Integer) literal.integer = std::strtoll(literal.text.c_str(), nullptr, 10);
          else if (left == Type::Float) literal.number = std::strtod(literal.text.c_str(), nullptr);
          else if (left == Type::Boolean) literal.boolean = literal.text == "true";

          Expression comparison = node;
          comparison.children[1] = std::move(literal);
          return expression(comparison);
        }

        Type comparison_type = left;
        if (is_numeric(left) && is_numeric(right)) {
          comparison_type = (left == Type::Float || right == Type::Float) ? Type::Float : Type::Integer;
        }

        convert(expression(node.children[0]), comparison_type);
        convert(expression(node.children[1]), comparison_type);
        depth--;

        static const uint8_t comparisons[] = {CompareLess, CompareLessEqual, CompareGreater, CompareGreaterEqual, CompareEqual, CompareNotEqual};
        uint8_t comparison_kind = comparisons[static_cast<int>(node.operation) - static_cast<int>(Operation::Less)];

        if (comparison_type == Type::Integer) emit(CompareInteger).kind = comparison_kind;
        else if (comparison_type == Type::Float) emit(CompareDouble).kind = comparison_kind;
        else if (comparison_type == Type::Boolean) emit(comparison_kind == CompareEqual ? EqualBoolean : NotEqualBoolean);
        else emit(comparison_kind == CompareEqual ? EqualString : NotEqualString);

        return Type::Boolean;
      }

      case Operation::And:
      case Operation::Or: {
        expression(node.children[0]);

        size_t jump = program.code_.size();
        emit(node.operation == Operation::And ? JumpIfFalseKeep : JumpIfTrueKeep);
        emit(Pop);
        depth--;

        expression(node.children[1]);
        program.code_[jump].operand = static_cast<int32_t>(program.code_.size());

        return Type::Boolean;
      }

      case Operation::Conditional: {
        Type result_type = type_of(node, environment);
        expression(node.children[0]);

        size_t jump_to_else = program.code_.size();
        emit(JumpIfFalsePop);
        depth--;

        convert(expression(node.children[1]), result_type);
        size_t jump_to_end = program.code_.size();
        emit(Jump);
        depth--;

        program.code_[jump_to_else].operand = static_cast<int32_t>(program.code_.size());
        convert(expression(node.children[2]), result_type);
        program.code_[jump_to_end].operand = static_cast<int32_t>(program.code_.size());

        return result_type;
      }
    }

    return Type::Unknown;
  }

  void statement(const Statement& statement) {
    SlotBase* variable_slot = slot(statement.variable);
    SlotKind kind = slot_kind(*variable_slot);
    Type type = type_of(kind);

    if (statement.operation == Assign::Set) {
      convert(expression(statement.value), type);
    } else {
      auto& load = emit(Load);
      load.slot = variable_slot;
      load.kind = static_cast<uint8_t>(kind);
      push();

      convert(expression(statement.value), type);
      depth--;

      static const uint8_t integer_operations[] = {0, AddInteger, SubtractInteger, MultiplyInteger, DivideInteger};
      static const uint8_t double_operations[] = {0, AddDouble, SubtractDouble, MultiplyDouble, DivideDouble};
      const int index = static_cast<int>(statement.operation);
      emit(type == Type::Integer ? integer_operations[index] : double_operations[index]);
    }

    auto& store = emit(Store);
    store.slot = variable_slot;
    store.kind = static_cast<uint8_t>(kind);
    depth--;
  }
};

Program Program::compile(const Code& code, const Environment& environment, Blackboard& blackboard) {
  Program program;
  Compiler compiler{program, environment, blackboard};

  if (code.is_condition) compiler.expression(code.condition);
  for (auto& statement : code.statements) compiler.statement(statement);

  program.stack_.resize(static_cast<size_t>(compiler.max_depth) + 1);
  return program;
}

bool Program::test() {
  execute();
  return stack_[0].boolean;
}

void Program::run() { execute(); }

namespace {

template <class T>
T& slot_value(SlotBase* slot) {
  return static_cast<Slot<T>*>(slot)->value;
}

template <class T, class V>
void store(SlotBase* slot, V value) {
  T& destination = slot_value<T>(slot);
  T new_value = static_cast<T>(value);

  if (destination != new_value) {
    destination = new_value;
    slot->bump();
  }
}

template <class T>
bool compare(uint8_t kind, T left, T right) {
  switch (kind) {
    case CompareLess: return left < right;
    case CompareLessEqual: return left <= right;
    case CompareGreater: return left > right;
    case CompareGreaterEqual: return left >= right;
    case CompareEqual: return left == right;
    default: return left != right;
  }
}

}  // namespace

void Program::execute() {
  // 次に積む位置
  Value* stack_top = stack_.data();

  const Instruction* code = code_.data();
  const size_t code_size = code_.size();

  for (size_t program_counter = 0; program_counter < code_size; program_counter++) {
    const Instruction& instruction = code[program_counter];

    switch (instruction.operation) {
      case ConstantInteger:
        (stack_top++)->integer = instruction.integer;
        break;
      case ConstantDouble:
        (stack_top++)->number = instruction.number;
        break;
      case ConstantBoolean:
        (stack_top++)->boolean = instruction.integer != 0;
        break;
      case ConstantString:
        (stack_top++)->text = &strings_[static_cast<size_t>(instruction.operand)];
        break;

      case Load:
        switch (static_cast<SlotKind>(instruction.kind)) {
          case SlotKind::Boolean: stack_top->boolean = slot_value<bool>(instruction.slot); break;
          case SlotKind::Integer32: stack_top->integer = slot_value<int32_t>(instruction.slot); break;
          case SlotKind::Integer64: stack_top->integer = slot_value<int64_t>(instruction.slot); break;
          case SlotKind::UnsignedInteger32: stack_top->integer = slot_value<uint32_t>(instruction.slot); break;
          case SlotKind::Double: stack_top->number = slot_value<double>(instruction.slot); break;
          case SlotKind::Float: stack_top->number = slot_value<float>(instruction.slot); break;
          case SlotKind::String: stack_top->text = &slot_value<std::string>(instruction.slot); break;
          case SlotKind::None: break;
        }
        stack_top++;
        break;

      case Store: {
        const Value value = *--stack_top;
        switch (static_cast<SlotKind>(instruction.kind)) {
          case SlotKind::Boolean: store<bool>(instruction.slot, value.boolean); break;
          case SlotKind::Integer32: store<int32_t>(instruction.slot, value.integer); break;
          case SlotKind::Integer64: store<int64_t>(instruction.slot, value.integer); break;
          case SlotKind::UnsignedInteger32: store<uint32_t>(instruction.slot, value.integer); break;
          case SlotKind::Double: store<double>(instruction.slot, value.number); break;
          case SlotKind::Float: store<float>(instruction.slot, value.number); break;
          case SlotKind::String: store<std::string>(instruction.slot, *value.text); break;
          case SlotKind::None: break;
        }
        break;
      }

      case IntegerToDouble:
        stack_top[-1].number = static_cast<double>(stack_top[-1].integer);
        break;
      case SecondIntegerToDouble:
        stack_top[-2].number = static_cast<double>(stack_top[-2].integer);
        break;

      case NegateInteger:
        stack_top[-1].integer = -stack_top[-1].integer;
        break;
      case NegateDouble:
        stack_top[-1].number = -stack_top[-1].number;
        break;
      case Not:
        stack_top[-1].boolean = !stack_top[-1].boolean;
        break;

      case AddInteger:
        stack_top--;
        stack_top[-1].integer += stack_top->integer;
        break;
      case SubtractInteger:
        stack_top--;
        stack_top[-1].integer -= stack_top->integer;
        break;
      case MultiplyInteger:
        stack_top--;
        stack_top[-1].integer *= stack_top->integer;
        break;
      // 0 除算は例外にせず 0 にする
      case DivideInteger:
        stack_top--;
        stack_top[-1].integer = stack_top->integer ? stack_top[-1].integer / stack_top->integer : 0;
        break;
      case ModuloInteger:
        stack_top--;
        stack_top[-1].integer = stack_top->integer ? stack_top[-1].integer % stack_top->integer : 0;
        break;

      case AddDouble:
        stack_top--;
        stack_top[-1].number += stack_top->number;
        break;
      case SubtractDouble:
        stack_top--;
        stack_top[-1].number -= stack_top->number;
        break;
      case MultiplyDouble:
        stack_top--;
        stack_top[-1].number *= stack_top->number;
        break;
      case DivideDouble:
        stack_top--;
        stack_top[-1].number /= stack_top->number;
        break;

      case CompareInteger:
        stack_top--;
        stack_top[-1].boolean = compare(instruction.kind, stack_top[-1].integer, stack_top->integer);
        break;
      case CompareDouble:
        stack_top--;
        stack_top[-1].boolean = compare(instruction.kind, stack_top[-1].number, stack_top->number);
        break;
      case EqualBoolean:
        stack_top--;
        stack_top[-1].boolean = stack_top[-1].boolean == stack_top->boolean;
        break;
      case NotEqualBoolean:
        stack_top--;
        stack_top[-1].boolean = stack_top[-1].boolean != stack_top->boolean;
        break;
      case EqualString:
        stack_top--;
        stack_top[-1].boolean = *stack_top[-1].text == *stack_top->text;
        break;
      case NotEqualString:
        stack_top--;
        stack_top[-1].boolean = *stack_top[-1].text != *stack_top->text;
        break;

      case JumpIfFalseKeep:
        if (!stack_top[-1].boolean) program_counter = static_cast<size_t>(instruction.operand) - 1;
        break;
      case JumpIfTrueKeep:
        if (stack_top[-1].boolean) program_counter = static_cast<size_t>(instruction.operand) - 1;
        break;
      case JumpIfFalsePop:
        if (!(--stack_top)->boolean) program_counter = static_cast<size_t>(instruction.operand) - 1;
        break;
      case Jump:
        program_counter = static_cast<size_t>(instruction.operand) - 1;
        break;
      case Pop:
        stack_top--;
        break;
    }
  }
}

}  // namespace kodama::script
