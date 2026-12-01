#include "kodama/tree/codegen.hpp"

#include <cstdio>
#include <sstream>

namespace kodama::codegen {

namespace {

std::string lit(const std::string& s) {
  std::string out = "\"";
  for (unsigned char c : s) {
    switch (c) {
      case '"': out += "\\\""; break;
      case '\\': out += "\\\\"; break;
      case '\n': out += "\\n"; break;
      case '\t': out += "\\t"; break;
      default:
        if (c < 0x20) {
          char buf[8];
          std::snprintf(buf, sizeof buf, "\\%03o", c);
          out += buf;
        } else {
          out += static_cast<char>(c);
        }
    }
  }
  return out + "\"";
}

template <class V>
std::string ints(const V& v) {
  std::string out = "{";
  for (size_t i = 0; i < v.size(); i++) out += (i ? ", " : "") + std::to_string(v[i]);
  return out + "}";
}

void emit_def(std::ostream& o, const TreeDef& d, size_t idx) {
  o << "const std::shared_ptr<const kodama::TreeDef>& def_" << idx << "() {\n";
  o << "  static const std::shared_ptr<const kodama::TreeDef> d = [] {\n";
  o << "    auto d = std::make_shared<kodama::TreeDef>();\n";
  o << "    d->nodes = {\n";
  for (auto& n : d.nodes)
    o << "        {K::" << kind_name(n.kind) << ", " << n.end << ", " << n.leaf << ", " << n.param << ", "
      << n.param2 << "},\n";
  o << "    };\n    d->names = {";
  for (size_t i = 0; i < d.names.size(); i++) o << (i ? ", " : "") << lit(d.names[i]);
  o << "};\n    d->leaves = {\n";
  for (auto& l : d.leaves) {
    o << "        {" << lit(l.type) << ", {";
    for (size_t i = 0; i < l.attrs.size(); i++)
      o << (i ? ", " : "") << "{" << lit(l.attrs[i].first) << ", " << lit(l.attrs[i].second) << "}";
    o << "}},\n";
  }
  o << "    };\n";
  o << "    d->max_depth = " << d.max_depth << ";\n";
  o << "    d->par_need_s = " << ints(d.par_need_s) << ";\n";
  o << "    d->par_need_f = " << ints(d.par_need_f) << ";\n";
  o << "    d->reactive_scratch = " << ints(d.reactive_scratch) << ";\n";
  o << "    d->parallel_strands = " << ints(d.parallel_strands) << ";\n";
  o << "    d->strand_count = " << d.strand_count << ";\n";
  o << "    return d;\n  }();\n  return d;\n}\n\n";
}

}  // namespace

Output generate(const TreeFile& file, const Options& opt) {
  const bool dev = !opt.dev_path.empty();
  Output out;
  {
    std::ostringstream h;
    h << "// kodama_codegen が生成。編集しないこと\n#pragma once\n"
      << "#include <memory>\n#include <string>\n#include <string_view>\n\n#include <kodama/hot_tree.hpp>\n\n"
      << "namespace " << opt.ns << " {\n\n"
      << "inline constexpr bool kDevBuild = " << (dev ? "true" : "false") << ";\n"
      << "std::string_view main_id();\n"
      << "std::shared_ptr<const kodama::TreeDef> get(std::string_view id);\n"
      << "const char* source_path();  // 開発ビルドで監視するファイル。本番ビルドでは \"\"\n\n"
      << "inline kodama::HotTree make(std::string_view id, const kodama::Registry& registry,\n"
      << "                            std::shared_ptr<kodama::Blackboard> bb = std::make_shared<kodama::Blackboard>()) {\n"
      << "  return kodama::HotTree([id = std::string(id)] { return get(id); }, source_path(), registry, std::move(bb));\n"
      << "}\n\n}  // namespace " << opt.ns << "\n";
    out.header = h.str();
  }
  std::ostringstream s;
  s << "// kodama_codegen が生成。編集しないこと\n#include \"" << opt.header_name << "\"\n\n";
  if (dev) {
    s << "#include <kodama/tree/tree_file.hpp>\n\n"
      << "namespace " << opt.ns << " {\n\n"
      << "std::string_view main_id() { return " << lit(file.main_id()) << "; }\n"
      << "const char* source_path() { return " << lit(opt.dev_path) << "; }\n"
      << "std::shared_ptr<const kodama::TreeDef> get(std::string_view id) {\n"
      << "  return kodama::TreeFile::load(source_path()).get(id);\n}\n\n";
  } else {
    s << "#include <kodama/core/status.hpp>\n\n"
      << "namespace " << opt.ns << " {\n\nnamespace {\nusing K = kodama::Kind;\n\n";
    auto ids = file.ids();
    for (size_t i = 0; i < ids.size(); i++) emit_def(s, *file.get(ids[i]), i);
    s << "}  // namespace\n\n"
      << "std::string_view main_id() { return " << lit(file.main_id()) << "; }\n"
      << "const char* source_path() { return \"\"; }\n"
      << "std::shared_ptr<const kodama::TreeDef> get(std::string_view id) {\n";
    for (size_t i = 0; i < ids.size(); i++) s << "  if (id == " << lit(ids[i]) << ") return def_" << i << "();\n";
    s << "  throw kodama::Error(\"unknown tree '\" + std::string(id) + \"'\");\n}\n\n";
  }
  s << "}  // namespace " << opt.ns << "\n";
  out.source = s.str();
  return out;
}

}  // namespace kodama::codegen
