#pragma once
#include "kodama/component/context.hpp"
#include "kodama/component/component.hpp"

namespace kodama {

// 条件。TreeBuilder::register_condition<T>("Name") で登録し、If・While などの式の中で呼ぶ。
//   <If if="IsBatteryLow(battery: battery, threshold: 0.3)"> ... </If>
// XML の要素としては書けない。Running を返さず、start も halt もない
class Condition : public Component {
 public:
  virtual bool evaluate(Context& context) = 0;
};

}  // namespace kodama
