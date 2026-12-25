#pragma once
#include <functional>
#include <memory>
#include <vector>

#include "kodama/blackboard/blackboard.hpp"
#include "script/ast/call.hpp"
#include "script/ast/expression.hpp"
#include "script/ast/statement.hpp"
#include "script/check/environment.hpp"
#include "script/evaluation/assigner.hpp"
#include "script/evaluation/evaluator.hpp"

namespace kodama::script {

// Call を、登録した Condition を呼ぶ式にする（Generator が渡す）
using CallCompiler = std::function<std::unique_ptr<BooleanEvaluator>(const Call& call)>;

// environment は infer(final = true) 済み、変数のスロットは blackboard に作成済みであること
std::unique_ptr<BooleanEvaluator> compile_condition(const Expression& condition, const Environment& environment, Blackboard& blackboard,
                                                     const CallCompiler& call);
std::vector<std::unique_ptr<Assigner>> compile_script(const std::vector<Statement>& statements, const Environment& environment,
                                                        Blackboard& blackboard, const CallCompiler& call);

// リテラルだけでできた型検査済みの式を計算し、同じ値のリテラルにする。実行時と同じ式の木で評価するので、結果も実行時と一致する
ExpressionPointer evaluate_literals(const Expression& expression);

}  // namespace kodama::script
