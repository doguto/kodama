# Built-in nodes

English | [日本語](builtin_nodes_ja.md)

Nodes usable without registration. Numeric attributes accept integer literals only.

## Control

| Node | Attributes | Behavior |
| --- | --- | --- |
| `Sequence` | | Runs children in order. `Failure` if any child fails; `Success` if all succeed |
| `SequenceWithMemory` | | Same as `Sequence`, but after a `Failure`, the next entry resumes from the failed child |
| `Fallback` | | Runs children in order. `Success` if any child succeeds; `Failure` if all fail |
| `Parallel` | `success_count`, `failure_count` | Runs children concurrently. Finishes when the success or failure count reaches its threshold and halts the rest. By default, `Success` when all succeed and `Failure` when one fails |
| `ParallelAll` | `max_failures` | Runs children concurrently and waits until all finish. `Failure` if the failure count is `max_failures` (default 1) or more |
| `IfElse` | `if` | Evaluates the condition on entry; runs the first child if true, the second if false. Two children |
| `Switch` / `SwitchN` | `variable`, `case_1`…`case_N` | Runs the first child whose `case_i` equals `variable`. The last child if none match. N+1 children |

- Negative thresholds for `Parallel` and `ParallelAll` count from the end (`-1` is the number of children)
- `Sequence` and `Fallback` resume from the Running child and do not re-evaluate earlier children. Use `While` to keep watching a condition

## Decorator

| Node | Attributes | Behavior |
| --- | --- | --- |
| `If` | `if`, `else` | Evaluates the condition on entry. Runs the child if true, otherwise `else` (default `Success`) |
| `While` | `if`, `else`, `loop_count` | Repeats the child while the condition is true. Evaluated every tick, even while the child is Running; when false, halts the child and returns `else` (default `Failure`). `Failure` if the child fails. `Success` after `loop_count` iterations (default `-1` is infinite) |
| `Inverter` | | Swaps `Success` and `Failure` |
| `ForceSuccess` | | Always `Success` |
| `ForceFailure` | | Always `Failure` |
| `Repeat` | `cycles` (required) | Repeats while the child succeeds; `Success` after `cycles` times. `Failure` if the child fails. `-1` is infinite |
| `Retry` | `attempts` (required) | Repeats while the child fails; `Failure` after `attempts` times. `Success` if the child succeeds. `-1` is infinite |
| `Timeout` | `milliseconds` (required) | Halts the child and returns `Failure` if it does not finish in time |
| `Delay` | `milliseconds` (required) | Waits, then runs the child |
| `KeepRunningUntilFailure` | | Runs the child again on the next tick if it succeeds. `Failure` on `Failure` |

`else` is `Success` or `Failure`. Condition syntax: [script.md](script.md).

## Action

| Node | Attributes | Behavior |
| --- | --- | --- |
| `AlwaysSuccess` | | `Success` |
| `AlwaysFailure` | | `Failure` |
| `Sleep` / `Wait` | `milliseconds` | `Running` until the time elapses, then `Success` |
| `Script` | `code` | Runs assignments and returns `Success` |

## Others

| Element | Content |
| --- | --- |
| `SubTree` | Calls another tree. [tree_definition.md](tree_definition.md) |
| `Variable` | Declares the type of a key. [tree_definition.md](tree_definition.md) |

## BehaviorTree.CPP attribute names

`num_cycles` (`Repeat`), `num_attempts` (`Retry`), `msec` (`Timeout`) and `delay_msec` (`Delay`) are also accepted. `RetryUntilSuccessful` is an alias for `Retry`.
