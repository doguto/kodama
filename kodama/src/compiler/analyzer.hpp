#pragma once
#include <map>
#include <string>
#include <string_view>

#include "compiler/catalog.hpp"
#include "compiler/ir.hpp"
#include "xml/xml.hpp"

namespace kodama {

// <Kodama> を解析し、意味的に正しい ir::Module を作る。定義ファイルの誤りはここで出し切る
class Analyzer {
 public:
  struct Options {
    // 登録されていない種別をエラーにし、入口のツリーの型をすべて確定させる。
    // false は登録内容を知らない検査ツール用で、未登録の種別のポートは検査しない
    bool strict = true;
  };

  // existing_keys は build に渡された Blackboard にすでにあるキーの型
  Analyzer(const NodeCatalog& catalog, std::map<std::string, const SlotType*, std::less<>> existing_keys, Options options)
      : catalog_(catalog), existing_keys_(std::move(existing_keys)), options_(options) {}

  // entry が空なら main のツリーを入口にする
  ir::Module analyze(const xml::Element& root, const std::string& file, std::string_view entry = {});

 private:
  const NodeCatalog& catalog_;
  std::map<std::string, const SlotType*, std::less<>> existing_keys_;
  Options options_;
};

}  // namespace kodama
