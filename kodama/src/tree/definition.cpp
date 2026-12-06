#include "kodama/detail/tree/definition.hpp"

namespace kodama {

uint32_t TreeDefinition::child_count(const uint32_t index) const {
  uint32_t count = 0;
  for (uint32_t child = first_child(index); child < nodes[index].end; child = next_sibling(child)) count++;
  return count;
}

}  // namespace kodama
