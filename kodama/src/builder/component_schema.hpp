#pragma once
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "kodama/blackboard/slot.hpp"
#include "kodama/component/component_category.hpp"
#include "kodama/component/component_factory.hpp"
#include "kodama/core/status.hpp"

namespace kodama::builder {

// 登録された種別ごとの、生成関数とポートの型
struct ComponentSchema {
  struct Port {
    std::string name;
    bool output = false;
    const SlotType* type = nullptr;
    bool has_default = false;
  };

  ComponentFactory factory;
  ComponentCategory category = ComponentCategory::Action;
  std::vector<Port> ports;

  // 組み込みの AlwaysSuccess / AlwaysFailure。副作用がなく、いつもこの Status を返す。
  // 同じ名前で登録し直すと消える
  std::optional<Status> constant;

  const Port* port(std::string_view name) const;
};

}  // namespace kodama::builder
