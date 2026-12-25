#include "builder/parser/xml_element.hpp"

namespace kodama::xml {

const std::string* Element::get_attribute_value(const std::string_view key) const {
  for (auto& [attribute_name, attribute_value] : attributes) {
    if (attribute_name == key) return &attribute_value;
  }

  return nullptr;
}

const std::vector<Location>* Element::positions_of(const std::string_view key) const {
  for (size_t index = 0; index < attributes.size(); index++)
    if (attributes[index].first == key) return &value_positions[index];
  return nullptr;
}

}  // namespace kodama::xml
