# Running

English | [日本語](running_ja.md)

## Tick loop

```cpp
auto tree = builder.build(sources, "Main", blackboard);

while (running) {
  if (tree->tick() != Status::Running) tree->initialize();
  tree->sleep(std::chrono::milliseconds(10));
}
tree->halt();
```

| Method | Behavior |
| --- | --- |
| `tick()` | Advances one period. Returns `Running`, `Success` or `Failure` |
| `initialize()` | Restarts a finished tree from the beginning. Not needed right after `build` |
| `halt()` | Halts running nodes (Action's `on_halt()`) and stops |
| `sleep(duration)` | Waits. Returns early with `true` if woken by `wake()` |

A finished tree stays stopped until `initialize()`.

## One Action per tick

At most one Action has `on_tick()` called per tick. When an Action returns `Success` and execution moves to the next Action, the next Action starts on the next tick. This treats one tick as one control period and keeps the work per tick even.

`Script`, `AlwaysSuccess` and `AlwaysFailure` are not counted. Children of `Parallel` are counted per child.

## Writing from other threads

Only one thread ticks. Access to the Blackboard from other threads is forbidden; send values with `post` instead.

```cpp
// From a sensor callback, etc.
tree->post<double>("battery", level);
tree->wake();
```

- Writes are applied at the start of the next `tick()`
- The type is explicit and must match the key's type
- `wake()` wakes a loop in `sleep` immediately
- `post` and `wake` take no locks

## Swapping trees

Reload the definition files and rebuild. If `build` fails, it only throws; the old tree is kept.

```cpp
auto next = builder.build(sources, "Main", blackboard);
tree->halt();
tree = std::move(next);
```

Passing the same Blackboard carries its values over.

## Virtual clock

Replace the clock for simulation and tests.

```cpp
static Clock::time_point simulated_time;
tree->set_clock([](void*) { return simulated_time; }, nullptr);
```

`Timeout`, `Delay`, `Sleep` and `context().now()` use this clock.

## Exceptions

Exceptions thrown by Actions and Conditions propagate out of `tick()` as is. The tree's state is not guaranteed to be consistent, so rebuild it.
