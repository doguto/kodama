# Coding style

English | [日本語](coding_style_ja.md)

## Splitting hpp and cpp

Applies to `kodama/include/` and `kodama/src/`. Tests, benchmarks and examples are excluded.

Declarations go in hpp, function bodies in cpp. Only the following may have bodies in hpp.

- Templates
- `constexpr` / `consteval` functions
- `= default` / `= delete`, and empty bodies (`virtual void halt() {}`)
- Constructors with only member initializers and an empty body
- Accessors that only return or assign a member (`blackboard() { return *blackboard_; }`, `path() { return path_; }`, etc.). Dereference and subscript are allowed; function calls are not

Forwarders that only call a member function (`halt() { main_.halt(); }`), functions with multiple statements, free functions (`inline`) and virtual function implementations go in cpp, however short.

### Exceptions

Functions called every tick may stay in hpp even if they do not fit the rules above, but only when moving them to cpp makes a measurable difference in `bench/`.

Each exception carries a comment starting with `// hpp:` stating the reason, so they can be listed with `grep "// hpp:"`.

```cpp
// hpp: called every tick
Status tick() {
  inbox_.drain(*blackboard_);
  context_.reset_tick_context();
  return main_.tick();
}
```
