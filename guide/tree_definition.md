# Definition files

English | [日本語](tree_definition_ja.md)

## Structure

```xml
<Kodama>
  <Tree id="Main">
    <Variable name="battery" type="float" initial_value="1.0"/>
    <Sequence>
      ...
    </Sequence>
  </Tree>
  <Tree id="Approach">
    ...
  </Tree>
</Kodama>
```

- A `<Tree>` has zero or more `<Variable>` elements followed by one node
- The entry tree is given as the second argument of `build`
- Nodes are built-ins ([builtin_nodes.md](builtin_nodes.md)) or registered names

## Variable

Declares the type of a key. Not needed for keys whose type is determined by ports or assignments; use it when the type cannot be inferred, such as keys `post`ed from outside.

```xml
<Variable name="detected_count" type="int"/>
<Variable name="holding" type="bool" initial_value="false"/>
```

- `type`: `int`, `float`, `bool`, `string`
- `initial_value`: value at `build`. If the passed Blackboard already has a value, that value takes precedence

## SubTree

Calls another tree. Expanded in `build`, so there is no runtime cost.

```xml
<Tree id="Main">
  <SubTree id="Approach" speed="0.8" target="{goal}"/>
</Tree>
<Tree id="Approach">
  <Approach speed="{speed}" target="{target}"/>
</Tree>
```

Keys in the callee are scoped to each call. Pass them as arguments to connect them to the outside.

| Syntax | Meaning |
| --- | --- |
| `target="{goal}"` | Connects the callee's `target` to the caller's `goal` |
| `speed="0.8"` | Passes a literal to the callee's `speed`. Not allowed for keys the callee writes |
| Not specified | A private key per call |
| `_autoremap="true"` | Connects unspecified keys to keys of the same name. Excludes keys starting with `_` |

- Passing a key that does not exist in the callee is an error in `build`
- Recursive calls are an error in `build`

### @ keys

`{@key}` in a SubTree argument connects to `key` of the entry tree from any depth.

```xml
<Tree id="Main">
  <SubTree id="Work"/>
</Tree>
<Tree id="Work">
  <SubTree id="Recharge" battery="{@battery}"/>
</Tree>
<Tree id="Recharge">
  <Charge battery="{battery}" target="0.9"/>
</Tree>
```

It can only be used in SubTree arguments.

## Multiple files

The files passed to `build` form one set. SubTree can call across files, and tree `id`s must be unique across all files.

```cpp
auto tree = builder.build({{main_text, "main.xml"}, {approach_text, "approach.xml"}}, "Main");
```

The application reads the files. The second value is the file name used in error messages.
