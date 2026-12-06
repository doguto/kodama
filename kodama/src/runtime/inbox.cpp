#include "kodama/detail/runtime/inbox.hpp"

namespace kodama {

Inbox::~Inbox() {
  Entry* list = head_.load(std::memory_order_acquire);
  while (list != nullptr) delete std::exchange(list, list->next);
}

}  // namespace kodama
