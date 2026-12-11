// kodama — ロボット向けの高速なビヘイビアツリーコア
//
//  * 定義ファイルは XmlParser → Analyzer → Optimizer → Generator の順に処理する。
//    定義の誤りは Analyzer が位置付きで出し切る。
//  * 葉は Action・SyncAction（XML の要素）と Condition（If / While などの式の中で呼ぶ）に分かれる。
//    stack に積まれる葉は Action と SyncAction で、1 tick に tick() される Action は1つ。
//    すぐ終わる SyncAction は数えない。
//  * ポートは Tree の生成時に解決する。In<T>/Out<T> は型付きスロットへのポインタを直接保持し、
//    リテラルは一度だけ変換する。
//  * 実行中のノードを stack に積み、次の tick はその先端から再開する。そのため長時間
//    実行されるアクションのコストは深さに依存しない。
//  * tick はシングルスレッド。他スレッドからは Tree::post() と Tree::wake() を使う。
#pragma once

#include "kodama/core/parse.hpp"
#include "kodama/core/status.hpp"
#include "kodama/blackboard/blackboard.hpp"
#include "kodama/blackboard/slot.hpp"
#include "kodama/component/condition.hpp"
#include "kodama/component/context.hpp"
#include "kodama/component/port.hpp"
#include "kodama/runtime/action.hpp"
#include "kodama/runtime/control.hpp"
#include "kodama/runtime/decorator.hpp"
#include "kodama/runtime/sync_action.hpp"
#include "kodama/tree.hpp"
#include "kodama/tree_builder.hpp"
