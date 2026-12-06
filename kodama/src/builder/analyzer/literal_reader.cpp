#include "builder/analyzer/literal_reader.hpp"

namespace kodama::builder {

bool LiteralReader::readable(const SlotType& type, const std::string& text) {
  SlotBase* slot = scratch_.anonymous(type);
  return type.parse(*slot, text);
}

}  // namespace kodama::builder
