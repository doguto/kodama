// kodama_check <trees.xml>...  定義ファイルの構文と構造を検査する（ビルド時に使う）
// 渡したファイルは 1 つの集まりとして扱う。SubTree はファイルをまたいで引ける
#include <cstdio>
#include <fstream>
#include <sstream>
#include <vector>

#include "builder/analyzer/analyzer.hpp"
#include "builder/component_registry.hpp"

int main(int argument_count, char** arguments) {
  if (argument_count < 2) {
    std::fprintf(stderr, "usage: kodama_check <trees.xml>...\n");
    return 2;
  }

  // 登録された葉はアプリにしか分からないので、未登録の種別のポートは検査しない
  kodama::builder::ComponentRegistry registry;
  kodama::builder::add_builtin_actions(registry);

  try {
    std::vector<kodama::xml::Element> documents;
    for (int index = 1; index < argument_count; index++) {
      const std::string path = arguments[index];

      std::ifstream in(path, std::ios::binary);
      if (!in) throw kodama::Error(path + ": cannot open");

      std::stringstream stream;
      stream << in.rdbuf();
      documents.push_back(kodama::xml::parse(stream.str(), path));
    }

    std::vector<const kodama::xml::Element*> document_pointers;
    for (const auto& document : documents) document_pointers.push_back(&document);

    kodama::builder::Analyzer analyzer(registry, {}, {false});
    analyzer.check(document_pointers);
  } catch (const std::exception& error) {
    std::fprintf(stderr, "%s\n", error.what());
    return 1;
  }

  return 0;
}
