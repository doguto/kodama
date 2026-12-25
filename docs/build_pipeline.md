# Build pipeline

English | [日本語](build_pipeline_ja.md)

How a `Tree` is built from a definition file.

```mermaid
flowchart TD
  P[XmlParser] -- xml::Element --> A[Analyzer]
  A -- ir::Tree --> O[Optimizer]
  O -- ir::Tree --> G[Generator]
  G -- Tree --> done((run))
```

| Stage | Input → Output | Responsibility | Source |
| --- | --- | --- | --- |
| XmlParser | text → `xml::Element` | XML parsing | `src/builder/parser/` |
| Analyzer | `xml::Element` → `ir::Tree` | Syntax and structure checks, SubTree expansion, port checks, script parsing, type inference | `src/builder/analyzer/` |
| Optimizer | `ir::Tree` → `ir::Tree` | Optimizations that do not change behavior ([optimization.md](optimization.md)) | `src/builder/optimizer/` |
| Generator | `ir::Tree` → `Tree` | Slot allocation, creating runtime nodes and connecting ports, compiling expressions | `src/builder/generator/` |

Only `TreeBuilder` is public. The stages and the intermediate representation are internal.

## Errors

- All errors are `kodama::Error` with `file:line:column`
- The Analyzer reports every error in the definition file. Later stages report nothing except errors raised while creating registered node types
- Errors never occur during a tick

## Intermediate representation (IR)

A tree with SubTrees expanded, produced by the Analyzer from the entry tree (`src/builder/ir/`). It stays hierarchical so the Optimizer can rewrite it easily.

- One type per kind of node (`Repeat`, `Parallel`, `Switch`, ...), holding only the parameters of that kind. Built-ins without parameters share `Decorator` and `Control`, told apart by `kind`
- Types with children derive from `SingleChildNode` (one child) or `MultipleChildrenNode` (one or more). Child counts are enforced by the types
- Per-kind processing is written as a `Visitor`. Adding a kind makes any processing that does not handle it fail to compile
- Conditions are not nodes; they are calls inside expressions (`src/script/ast/`)
- Each node keeps its location in the source file, so errors from any stage carry a location
- `TreeBuilder::dump_ir` prints the IR just before it is passed to the Generator

## Analyzer

- Analyzes each tree on its own and produces a signature (key types and whether each key is written). SubTree calls are checked against the signature only
- A SubTree is expanded by copying the callee's expanded tree and renaming its keys. Keys not passed as arguments become private keys per call
- Types are inferred to a fixed point from ports, `<Variable>`, callee signatures and script assignments

## Generator

- Walks the IR in pre-order and creates one runtime node per node (built-ins from `src/builtin/`, registered types as their own instances)
- Sets ports to pointers to slots. Conditions and scripts are compiled into typed expression trees
- The IR is discarded after building. `Tree` keeps only the runtime nodes and the maximum depth

## Port declaration

On construction, `In<T>` / `Out<T>` declare their name, type and default value to a receiver set up by the builder. `register_node<T>` / `register_condition<T>` construct `T` once to read its ports and then discard it. This lets the Analyzer check ports before creating any leaf.

Therefore, leaf constructors must not have side effects, and the set of ports must not change conditionally.
