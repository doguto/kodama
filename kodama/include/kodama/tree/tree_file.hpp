#pragma once
#include <map>
#include <memory>
#include <string>
#include <string_view>
#include <vector>

#include "kodama/tree/definition.hpp"

namespace kodama {

// XML のツリー定義ファイル。読み込み時に全ツリーを SubTree 展開・検証・解析する。
//
//   <Kodama main="Main">
//     <Tree id="Main"> <Sequence> ... <SubTree id="Pick" target="{box}"/> </Sequence> </Tree>
//     <Tree id="Pick"> ... </Tree>
//   </Kodama>
class TreeFile {
 public:
  static TreeFile parse(std::string_view text, const std::string& filename = "<string>");
  static TreeFile load(const std::string& path);

  // 無ければ Error
  std::shared_ptr<const TreeDefinition> get(std::string_view id) const;

  std::shared_ptr<const TreeDefinition> main() const { return get(main_); }
  const std::string& main_id() const { return main_; }
  std::vector<std::string> ids() const;

 private:
  std::string main_;
  std::map<std::string, std::shared_ptr<const TreeDefinition>, std::less<>> trees_;
};

}  // namespace kodama
