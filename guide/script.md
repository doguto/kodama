# Script

English | [日本語](script_ja.md)

A small expression language for conditions and assignments. Types are checked in `build`.

## Where it is used

| Location | Content |
| --- | --- |
| `<Script code="...">` | Assignments, separated by `;`. Always `Success` |
| `<If if="...">`, `<While if="...">`, `<IfElse if="...">` | Condition expression |
| `<Switch variable="..." case_1="...">` | Compares the `variable` key with each `case_N` value |

```xml
<Script code="retry := 0; target := 'dock'"/>
<If if="retry &lt; 3 &amp;&amp; !holding"> ... </If>
```

Inside XML attributes, write `<` as `&lt;` and `&` as `&amp;`.

## Types

| Type | Literal | Blackboard type |
| --- | --- | --- |
| int | `3` | `int64_t` (`int32_t` and `uint32_t` also allowed) |
| float | `0.5`, `1e-3` | `double` (`float` also allowed) |
| bool | `true`, `false` | `bool` |
| string | `'dock'`, `"dock"` | `std::string` |

Keys of other types cannot be used from scripts.

Key types are inferred from port types, `<Variable>` and assigned values. A key whose type cannot be determined is an error; declare it with `<Variable>`.

## Operators

From lowest to highest precedence.

| Operator | Notes |
| --- | --- |
| `c ? a : b` | |
| `\|\|` | bool only |
| `&&` | bool only |
| `==` `!=` | Same types, or numbers |
| `<` `<=` `>` `>=` | Numbers only |
| `+` `-` | Numbers only |
| `*` `/` `%` | `%` is int only |
| `!` `-` (unary) | |

Operations mixing int and float yield float.

## Assignment

```
x := 1; y += 2
```

`:=` and `=` are the same. Compound assignments are `+=`, `-=`, `*=` and `/=`. Assigning an int to a float key is allowed; the reverse is not.

## Calling Conditions

Call a registered Condition as `Name(port: value, ...)`. Values are keys or literals.

```xml
<While if="!IsBatteryLow(battery: battery, threshold: 0.3)"> ... </While>
```

Argument types are checked against the port types. The result is a bool.
