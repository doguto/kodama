// kodama_codegen <in.xml> <out_dir> <namespace> [--dev]
// <out_dir>/<namespace>.hpp と .cpp を出力する。内容が同じなら書き換えない（再コンパイルを避ける）。
#include <kodama/tree/codegen.hpp>

#include <cstdio>
#include <filesystem>
#include <fstream>
#include <sstream>
#include <string>

namespace fs = std::filesystem;

static void write_if_changed(const fs::path& p, const std::string& s) {
  std::ifstream in(p, std::ios::binary);
  if (in) {
    std::stringstream ss;
    ss << in.rdbuf();
    if (ss.str() == s) return;
  }
  std::ofstream(p, std::ios::binary) << s;
}

int main(int argc, char** argv) {
  if (argc < 4 || argc > 5 || (argc == 5 && std::string(argv[4]) != "--dev")) {
    std::fprintf(stderr, "usage: kodama_codegen <in.xml> <out_dir> <namespace> [--dev]\n");
    return 2;
  }
  try {
    fs::path in = fs::absolute(argv[1]);
    auto file = kodama::TreeFile::load(in.string());  // どちらのモードでも構文・構造はここで検査
    kodama::codegen::Options opt;
    opt.ns = argv[3];
    opt.header_name = opt.ns + ".hpp";
    if (argc == 5) opt.dev_path = in.string();
    auto out = kodama::codegen::generate(file, opt);
    fs::path dir = argv[2];
    fs::create_directories(dir);
    write_if_changed(dir / (opt.ns + ".hpp"), out.header);
    write_if_changed(dir / (opt.ns + ".cpp"), out.source);
  } catch (const std::exception& e) {
    std::fprintf(stderr, "%s\n", e.what());
    return 1;
  }
}
