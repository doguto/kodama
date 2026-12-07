# Checking and debugging

English | [日本語](checking_ja.md)

## Checks in build

`build` checks the definition files and throws `kodama::Error` on errors. Messages include the location.

```
trees.xml:12:7: <Approach> requires port 'target'
```

Main checks:

- XML syntax, unknown elements and attributes
- Number of children (one for a Decorator, one or more for a Control, etc.)
- Port names, required ports, whether literals parse as the port type
- Key type mismatches (between ports, `<Variable>` and scripts)
- Script syntax and types
- Unknown SubTree ids, nonexistent keys, recursion

A tick never fails due to a type or key error.

## Build-time checks

`kodama_check_trees` checks definition files when the application is built. The application fails to build if they contain errors.

```cmake
kodama_check_trees(app FILES main.xml approach.xml)
```

- `FILES` is the set of files passed together to `build`. Use a separate call for each set built separately
- Registered nodes are known only when the application runs, so their ports are not checked

Also available as a command.

```sh
kodama_check main.xml approach.xml
```

## dump_ir

Renders the tree `build` actually creates (after SubTree expansion and optimization) as a string. Same arguments as `build`.

```cpp
std::cout << builder.dump_ir(sources, "Main", blackboard);
```

To compare with optimization disabled, use `builder.set_optimization(false)`. Optimization details: [`docs/optimization.md`](../docs/optimization.md).

## Runtime state

```cpp
tree->running_path();  // Indices of Running nodes (root to tip)
tree->size();          // Number of nodes
```
