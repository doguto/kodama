#include "script/check/slot_kind.hpp"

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
      break;
  }
  return Type::Unknown;
}

}  // namespace kodama::script
