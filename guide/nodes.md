# Nodes

English | [日本語](nodes_ja.md)

Four kinds of nodes can be user-defined. Each is registered with `TreeBuilder` under a name and written by that name in definition files.

| Base class | Children | In definition files | Registration |
| --- | --- | --- | --- |
| `Action` | None | Element | `register_node` |
| `Condition` | None | Called inside expressions | `register_condition` |
| `Decorator` | One | Element | `register_node` |
| `Control` | One or more | Element | `register_node` |

## Action

A leaf that makes the robot do work.

```cpp
struct MoveTo : Action {
  In<std::string> goal{this, "goal"};

  void on_start() override { /* once on entry: send the goal, etc. */ }
  Status on_tick() override { return arrived() ? Status::Success : Status::Running; }
  void on_halt() override { /* only when halted while Running: stop, etc. */ }
};
```

- `on_start()`: once before `on_tick()`, when entered from a non-Running state
- `on_tick()`: returns `Running`, `Success` or `Failure`. If `Running`, called again on the next tick
- `on_halt()`: when halted while `Running` by `Timeout`, `While`, etc.
- At most one Action has `on_tick()` called per tick. Details: [running.md](running.md)

## Condition

A leaf that returns a bool. Never returns `Running`, and has no `on_start` or `on_halt`. Ports are `In` only.

```cpp
struct IsBatteryLow : Condition {
  In<double> battery{this, "battery"};
  In<double> threshold{this, "threshold"};

  bool evaluate() override { return *battery < *threshold; }
};
```

Cannot be written as an element; called as `Name(port: value, ...)` inside expressions such as `If` and `While`.

```xml
<If if="!IsBatteryLow(battery: battery, threshold: 0.3)"> ... </If>
```

## Registration

```cpp
TreeBuilder builder;
builder.register_node<MoveTo>("MoveTo");
builder.register_condition<IsBatteryLow>("IsBatteryLow");

// Remaining arguments go to the constructor. They are copied for every tree built, so pass shared objects with std::ref
builder.register_node<Grasp>("Grasp", std::ref(arm));
```

The constructor is also called once at registration to read the ports. Keep constructors free of side effects.

## Time

`context().now()` returns the tick time. Same value within a tick. `Timeout`, `Delay` and `Sleep` use the same clock.

```cpp
void on_start() override { deadline = context().now() + std::chrono::seconds(2); }
```

`context()` is not available in the constructor.

## Decorator and Control

Nodes that change how children run. Only when the built-ins ([builtin_nodes.md](builtin_nodes.md)) are not enough.

No recursive calls; the return value says whether to enter a child or finish.

| Return value | Meaning |
| --- | --- |
| `enter_child()` (`enter_child(position)` for Control) | Enters a child. `next(Status)` is called when the child finishes |
| `done(status)` | Finishes with `status` |
| `stay()` | Stays `Running`; `tick()` is called again on the next tick |

```cpp
// Success after the child succeeds n times
struct CountSuccess : Decorator {
  In<int> count{this, "n"};
  int succeeded = 0;

  NodeResult tick() override {
    succeeded = 0;
    return enter_child();
  }

  NodeResult next(Status child_status) override {
    if (child_status == Status::Failure) return done(Status::Failure);
    if (++succeeded >= *count) return done(Status::Success);
    return enter_child();
  }
};
```

To keep watching a condition while the child is `Running`, call `enable_check()` in the constructor and implement `check()`. `check()` is called every tick before the child; returning anything other than `Running` halts the child and finishes with that Status.

```cpp
struct StopWhen : Decorator {
  In<bool> stop{this, "stop"};

  StopWhen() { enable_check(); }

  NodeResult tick() override { return *stop ? done(Status::Failure) : enter_child(); }
  Status check() override { return *stop ? Status::Failure : Status::Running; }
};
```

Override `halt()` to reset state when halted.
