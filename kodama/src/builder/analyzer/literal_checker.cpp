#include "builder/analyzer/literal_checker.hpp"

#include "builder/analyzer/diagnostics.hpp"

namespace kodama::builder {

bool LiteralChecker::readable(const SlotType& type, const std::string& text) {
  SlotBase* slot = scratch_.anonymous(type);
  return type.parse(*slot, text);
}

void LiteralChecker::check(
  const Location& location,
  const std::string& description,
  const SlotType& type,
  const std::string& type_text,
  const std::string& text
) {
  if (!type.parse) fail(location, description + " is " + type_text + ", which cannot be written as a literal");
  if (!readable(type, text)) fail(location, description + ": cannot read '" + text + "' as " + type_text);
}

}  // namespace kodama::builder
