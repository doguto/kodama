#include "builder/analyzer/key_notation.hpp"

namespace kodama::builder {

bool is_key(const std::string& raw) { return raw.size() >= 2 && raw.front() == '{' && raw.back() == '}'; }

std::string strip_braces(const std::string& raw) { return raw.substr(1, raw.size() - 2); }

ir::Argument argument_of(const std::string& resolved) {
  if (is_key(resolved)) return {ir::Argument::Form::Key, strip_braces(resolved)};
  return {ir::Argument::Form::Literal, resolved};
}

bool is_root_key(const std::string& key) { return !key.empty() && key[0] == '@'; }

std::string strip_root_mark(const std::string& key) { return is_root_key(key) ? key.substr(1) : key; }

std::string use_port_name(const std::string& key) { return "{" + key + "}"; }

}  // namespace kodama::builder
