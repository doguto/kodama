#include "compiler/analyzer/signature_builder.hpp"

#include <functional>
#include <map>

#include "compiler/analyzer/key_type.hpp"
#include "compiler/type_name.hpp"
#include "script/check.hpp"

namespace kodama::analyzer {

ir::Signature SignatureBuilder::build() const {
  const SourceFile& source = context_.source();
  const KeyUsage& usage = context_.usage;

  // C++ の型まで決まったキーと、それを決めた場所
  struct Known {
    const SlotType* type;
    Location location;
  };
  std::map<std::string, Known, std::less<>> known;
  std::map<std::string, Location, std::less<>> first_seen;

  for (auto& use : usage.key_uses) {
    first_seen.emplace(use.key, use.location);
    if (!use.type) continue;

    auto found = known.find(use.key);
    if (found == known.end()) {
      known[use.key] = {use.type, use.location};
      continue;
    }

    if (*found->second.type->type != *use.type->type) {
      source.fail(
          use.location,
          "'" + use.key + "' is " + type_name(*use.type) + " here, but " + type_name(*found->second.type) + " in " +
              source.where(found->second.location));
    }
  }

  script::Environment environment;

  // 外からスクリプトの型が決まるキー（<Variable> と、呼び出し先のスクリプトだけが使うキー）
  auto declare = [&](const std::string& name, script::Type type, Location location, const std::string& head) {
    first_seen.emplace(name, location);

    auto found = known.find(name);
    if (found != known.end() && script_type_of(*found->second.type) != type) {
      source.fail(location, head + ", but it is " + type_name(*found->second.type) + " in " + source.where(found->second.location));
    }

    auto previous = environment.find(name);
    if (previous != environment.end() && previous->second.type != type) {
      source.fail(location, head + ", but it is " + script::type_name(previous->second.type) + " in " + source.where(first_seen.at(name)));
    }

    environment[name] = {type, true};
  };

  for (auto& variable : context_.variables) {
    declare(variable.name, variable.type, variable.location, "<Variable " + variable.name + "> is declared " + script::type_name(variable.type));
  }

  for (auto& use : usage.script_uses) {
    declare(use.key, use.type, use.location, "'" + use.key + "' is " + script::type_name(use.type) + " here");
  }

  for (auto* code : usage.codes) {
    std::function<void(const script::Expression&)> walk;
    auto check = [&](const std::string& name, Location location) {
      first_seen.emplace(name, location);

      auto found = known.find(name);
      if (found == known.end()) return;

      script::Type type = script_type_of(*found->second.type);
      if (type == script::Type::Unknown) {
        source.fail(location, "'" + name + "' is " + type_name(*found->second.type) + ", which scripts cannot use");
      }
      environment[name] = {type, true};
    };

    walk = [&](const script::Expression& expression) {
      if (expression.operation == script::Operation::Variable) check(expression.text, expression.location);
      for (auto& child : expression.children) walk(child);
    };

    if (code->is_condition) walk(code->condition);
    for (auto& statement : code->statements) {
      check(statement.variable, statement.location);
      walk(statement.value);
    }
  }

  script::infer(usage.codes, environment, context_.file.strict);

  ir::Signature out;
  auto add = [&](const std::string& key, const SlotType* type, bool exact) {
    out.keys.emplace(
        key, ir::Signature::Key{type, exact, usage.written.count(key) > 0, first_seen.count(key) ? first_seen.at(key) : Location{}});
  };

  for (auto& [key, entry] : known) add(key, entry.type, true);
  for (auto& [name, variable] : environment) {
    add(name, variable.type != script::Type::Unknown ? &canonical_type(variable.type) : nullptr, false);
  }
  for (auto& [key, location] : first_seen) add(key, nullptr, false);

  out.root_keys = usage.root_keys;
  return out;
}

}  // namespace kodama::analyzer
