# Ports and Blackboard

English | [日本語](ports_and_blackboard_ja.md)

Nodes pass values through the Blackboard (a table of keys and values). Nodes declare ports, and definition files bind ports to keys.

## Declaring ports

```cpp
struct Approach : Action {
  In<double> speed{this, "speed", 0.5};  // 0.5 if omitted
  In<std::string> target{this, "target"};  // required
  Out<bool> arrived{this, "arrived"};
  ...
};
```

- `In<T>`: read. `*speed`, `speed->`, `speed.get()`
- `Out<T>`: write. `arrived.set(true)`
- Ports are resolved in `build`. No key lookup by name during a tick

## In definition files

```xml
<Approach speed="0.8" target="{goal}" arrived="{done}"/>
```

| Syntax | Meaning |
| --- | --- |
| `speed="0.8"` | Literal. Converted once in `build` |
| `target="{goal}"` | Blackboard key `goal` |

- `Out` requires `{key}`
- Using the same key for ports of different types is an error in `build`
- Undeclared port names and omitted ports without a default are also errors in `build`

## Fixed keys

Bind a key chosen in C++, without writing it in the definition file.

```cpp
struct Localize : Action {
  Use<Pose> pose{this, "robot_pose"};
  ...
};

struct Approach : Action {
  ReadonlyUse<Pose> pose{this, "robot_pose"};
  ...
};
```

- `Use<T>` reads and writes. It has both the reads of `In<T>` and the writes of `Out<T>`
- `ReadonlyUse<T>` only reads, like `In<T>`. Conditions can only use this one
- Treated the same as a port written as `{robot_pose}`. Types are checked in `build`
- Inside a SubTree the key is remapped like any other key. Connect it from the caller with `robot_pose="{pose}"` or `_autoremap`
- Writing the key as `@robot_pose` points to the root `robot_pose` from a SubTree at any depth (same as `{@key}` in XML). No argument is needed. Use it for values the robot has only one of
- Attributes in definition files cannot point to it. A key may share its name with a port

## Custom types

Literals can be `std::string`, numbers and `bool` (`true`/`false`/`1`/`0`). For custom types, specialize `Parse`.

```cpp
struct Position { double x, y; };

template <>
struct kodama::Parse<Position> {
  static Position from(std::string_view text) {  // "1.0;2.0"
    auto separator = text.find(';');
    return {parse_value<double>(text.substr(0, separator)), parse_value<double>(text.substr(separator + 1))};
  }
};
```

Types without `Parse` can still be passed via `{key}`.

## Blackboard

Pass one to `build` to set initial values and read them from outside the tree.

```cpp
auto blackboard = std::make_shared<Blackboard>();
blackboard->set("goal", std::string("dock"));

auto tree = builder.build(sources, "Main", blackboard);
tree->blackboard().get<bool>("done");
```

- If omitted, `build` creates a new one
- Access from threads other than the tick thread is forbidden. From other threads, use `Tree::post` ([running.md](running.md))
- `<Variable>` types map to C++ types as `int` → `int64_t`, `float` → `double`, `bool` → `bool`, `string` → `std::string`

## Detecting changes

`In::version()` increments each time the value is written. Use it to check whether the value changed since last time.

```cpp
if (goal.version() != last_version) { last_version = goal.version(); replan(); }
```

When writing directly through `Out::reference()`, call `touch()` to bump the version.
