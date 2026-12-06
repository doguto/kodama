#include "kodama/blackboard/blackboard.hpp"

#include <algorithm>

namespace kodama {

namespace {

size_t align_up(size_t offset, size_t alignment) { return (offset + alignment - 1) / alignment * alignment; }

}  // namespace

Blackboard::~Blackboard() {
  for (auto& block : blocks_) {
    for (auto* slot : block.slots) slot->~SlotBase();
    ::operator delete(block.memory, std::align_val_t(block.alignment));
  }
}

SlotBase* Blackboard::slot(const std::string& key, const SlotType& type) {
  auto found = index_.find(key);
  if (found != index_.end()) {
    if (*found->second->type->type != *type.type) {
      throw Error("blackboard key '" + key + "' type mismatch: " + found->second->type->name() + " vs " + type.name());
    }
    return found->second;
  }

  SlotBase* created = create(type);
  index_.emplace(key, created);
  return created;
}

SlotBase* Blackboard::anonymous(const SlotType& type) { return create(type); }

bool Blackboard::has(const std::string& key) const { return index_.count(key) != 0; }

SlotBase* Blackboard::find(const std::string& key) const {
  auto found = index_.find(key);
  return found == index_.end() ? nullptr : found->second;
}

SlotBase* Blackboard::create(const SlotType& type) {
  void* memory = ::operator new(type.size, std::align_val_t(type.alignment));
  SlotBase* created = type.construct(memory);
  blocks_.push_back(Block{memory, type.alignment, {created}});
  return created;
}

void Blackboard::allocate(const std::vector<std::pair<std::string, const SlotType*>>& keys) {
  size_t size = 0;
  size_t alignment = alignof(std::max_align_t);
  std::vector<size_t> offsets;

  for (auto& [key, type] : keys) {
    if (index_.count(key)) {
      offsets.push_back(0);
      continue;
    }

    size = align_up(size, type->alignment);
    offsets.push_back(size);
    size += type->size;
    alignment = std::max(alignment, type->alignment);
  }

  if (size == 0) return;

  Block block{::operator new(size, std::align_val_t(alignment)), alignment, {}};
  auto* bytes = static_cast<std::byte*>(block.memory);

  for (size_t index = 0; index < keys.size(); index++) {
    auto& [key, type] = keys[index];
    if (index_.count(key)) continue;

    SlotBase* created = type->construct(bytes + offsets[index]);
    block.slots.push_back(created);
    index_.emplace(key, created);
  }

  blocks_.push_back(std::move(block));
}

}  // namespace kodama
