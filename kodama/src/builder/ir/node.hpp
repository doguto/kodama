#pragma once
#include <string>
#include <utility>

#include "kodama/core/location.hpp"

namespace kodama::builder::ir {

class Visitor;

class Node {
 public:
  virtual ~Node() = default;

  virtual void accept(Visitor& visitor) const = 0;

  std::string name;
  Location location;

 protected:
  Node(std::string name, const Location& location) : name(std::move(name)), location(location) {}
};

}  // namespace kodama::builder::ir
