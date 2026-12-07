// kodama_check <trees.xml>...  定義ファイルの構文と構造を検査する（ビルド時に使う）
#include <cstdio>
#include <fstream>
#include <sstream>

#include "builder/analyzer/analyzer.hpp"
#include "builder/catalog.hpp"

int main(int argument_count, char** arguments) {
  if (argument_count < 2) {
    std::fprintf(stderr, "usage: kodama_check <trees.xml>...\n");
    return 2;
  }

  // 登録された葉はアプリにしか分からないので、未登録の種別のポートは検査しない
  kodama::builder::NodeCatalog catalog;
  kodama::builder::add_builtin_actions(catalog);

  int bad = 0;
  for (int index = 1; index < argument_count; index++) {
    const std::string path = arguments[index];

    try {
      std::ifstream in(path, std::ios::binary);
      if (!in) throw kodama::Error(path + ": cannot open");

      std::stringstream stream;
      stream << in.rdbuf();

      kodama::builder::Analyzer analyzer(catalog, {}, {false});
      analyzer.check(kodama::xml::parse(stream.str(), path));
    } catch (const std::exception& error) {
      std::fprintf(stderr, "%s\n", error.what());
      bad++;
    }
  }

  return bad ? 1 : 0;
}
