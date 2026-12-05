#pragma once
#include <map>
#include <string>
#include <string_view>
#include <vector>

#include "builder/catalog.hpp"
#include "builder/ir.hpp"
#include "xml/xml.hpp"

namespace kodama::builder {

// <Kodama> を解析し、意味的に正しい ir::Module を作る。定義ファイルの誤りはここで出し切る
class Analyzer {
 public:
  struct Options {
    // 登録されていない種別をエラーにし、すべてのツリーの型を確定させる。
    // false は登録内容を知らない検査ツール用で、未登録の種別のポートは検査しない
    bool strict = true;
  };

  // existing_keys は build に渡された Blackboard にすでにあるキーの型
  Analyzer(const NodeCatalog& catalog, ir::KeyTypeTable existing_keys, Options options)
      : catalog_(catalog), existing_keys_(std::move(existing_keys)), options_(options) {}

  // documents は定義ファイルごとの <Kodama>。ツリーの id はファイルをまたいで一意でなければならない。
  // entry が空なら入口を決めず、すべてのツリーを検査だけする（検査ツール用）
  ir::Module analyze(const std::vector<const xml::Element*>& xml_elements, std::string_view entry_tree_id = {});

  ir::Module analyze(const xml::Element& document, std::string_view entry = {}) { return analyze({&document}, entry); }

 private:
  const NodeCatalog& catalog_;
  ir::KeyTypeTable existing_keys_;
  Options options_;
};

}  // namespace kodama::builder
