#pragma once
#include "compiler/catalog.hpp"

namespace kodama {

// 登録しなくても使える葉: AlwaysSuccess / AlwaysFailure / Sleep milliseconds（Wait は別名）。
// 同じ名前をユーザーが登録した場合はそちらが優先される。
void add_builtin_nodes(NodeCatalog& catalog);

}  // namespace kodama
