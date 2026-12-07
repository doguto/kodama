#pragma once
#include <cstdint>
#include <functional>
#include <memory>
#include <string>
#include <vector>

#include "kodama/blackboard/blackboard.hpp"
#include "script/check.hpp"
#include "script/evaluation.hpp"

namespace kodama::script {

// Operation::Call を、登録した Condition を呼ぶ式にする（Generator が渡す）
using CallCompiler = std::function<std::unique_ptr<BooleanExpression>(const Expression& call)>;

// environment は infer(final = true) 済み、変数のスロットは blackboard に作成済みであること
std::unique_ptr<BooleanExpression> compile_condition(const Expression& condition, const Environment& environment, Blackboard& blackboard,
                                                     const CallCompiler& call);
std::vector<std::unique_ptr<Assignment>> compile_script(const std::vector<Statement>& statements, const Environment& environment,
                                                        Blackboard& blackboard, const CallCompiler& call);

}  // namespace kodama::script
