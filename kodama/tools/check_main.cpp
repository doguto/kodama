// kodama_check <trees.xml>...  定義ファイルの構文と構造を検査する（ビルド時に使う）
#include <kodama/tree/tree_file.hpp>

#include <cstdio>

int main(int argument_count, char** arguments) {
  if (argument_count < 2) {
    std::fprintf(stderr, "usage: kodama_check <trees.xml>...\n");
    return 2;
  }

  int bad = 0;
  for (int index = 1; index < argument_count; index++) {
    try {
      kodama::TreeFile::load(arguments[index]);
    } catch (const std::exception& error) {
      std::fprintf(stderr, "%s\n", error.what());
      bad++;
    }
  }

  return bad ? 1 : 0;
}
