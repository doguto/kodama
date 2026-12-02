// kodama_check <trees.xml>...  定義ファイルの構文と構造を検査する（ビルド時に使う）
#include <kodama/tree/tree_file.hpp>

#include <cstdio>

int main(int argc, char** argv) {
  if (argc < 2) {
    std::fprintf(stderr, "usage: kodama_check <trees.xml>...\n");
    return 2;
  }
  int bad = 0;
  for (int i = 1; i < argc; i++) {
    try {
      kodama::TreeFile::load(argv[i]);
    } catch (const std::exception& e) {
      std::fprintf(stderr, "%s\n", e.what());
      bad++;
    }
  }
  return bad ? 1 : 0;
}
