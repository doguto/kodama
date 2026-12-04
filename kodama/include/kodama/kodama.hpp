// kodama — ロボット向けの高速なビヘイビアツリーコア
//
//  * 定義ファイルは XmlParser → Analyzer → Optimizer → Generator の順に処理する。
//    定義の誤りは Analyzer が位置付きで出し切る。
//  * ツリーは連続した配列に平坦化する。組み込みの制御ノードは単一のインタプリタで実行し、
//    ノードごとの mutex・時計・シグナルを持たない。
//  * ポートは Tree の生成時に解決する。In<T>/Out<T> は型付きスロットへのポインタを直接保持し、
//    リテラルは一度だけ変換する。
//  * pure な条件は入力スロットのバージョンでキャッシュし、reactive ガードは
//    入力が変わらない限りスキップする。
//  * 実行中パスを記録し、次の tick はその先端から再開する。そのため長時間
//    実行されるアクションのコストは深さに依存しない。
//  * tick はシングルスレッド。他スレッドからは Tree::post() と Tree::wake() を使う。
#pragma once

#include "kodama/core/parse.hpp"
#include "kodama/core/status.hpp"
#include "kodama/blackboard/blackboard.hpp"
#include "kodama/blackboard/port.hpp"
#include "kodama/blackboard/slot.hpp"
#include "kodama/node/context.hpp"
#include "kodama/node/decorator.hpp"
#include "kodama/node/leaf.hpp"
#include "kodama/trace/tracer.hpp"
#include "kodama/tree.hpp"
#include "kodama/tree_builder.hpp"
