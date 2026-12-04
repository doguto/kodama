#pragma once
#include <optional>
#include <vector>

#include "compiler/analyzer/expansion.hpp"
#include "compiler/analyzer/file_context.hpp"
#include "compiler/analyzer/key_usage.hpp"
#include "compiler/ir.hpp"

namespace kodama::analyzer {

// ツリー1本を辿るあいだ、各 Analyzer が共有するもの
struct TreeContext {
  explicit TreeContext(FileContext& file) : file(file) {}

  const SourceFile& source() const { return file.source; }

  FileContext& file;

  // 空なら単体の検査で、SubTree は展開しない
  std::optional<Expansion> expansion;

  KeyUsage usage;
  std::vector<ir::Variable> variables;
};

}  // namespace kodama::analyzer
