#include "builder/helper/location_helper.hpp"

namespace kodama::builder {

std::string file_name_of(const Location& location) { return location.file ? *location.file : std::string(); }

std::vector<Location> attribute_positions(const xml::Element& element, const std::string_view key) {
  if (auto* positions = element.positions_of(key)) return *positions;
  return {};
}

}  // namespace kodama::builder
