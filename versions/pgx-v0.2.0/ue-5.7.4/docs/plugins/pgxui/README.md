# PGXUI

**English** · [Español](README.es.md) · [Plugin catalog](../catalog.md)

Screen-stack, notification and widget-pool state services.

## Architecture: modules and dependencies

![PGXUI: 2 declared modules and 1 enabled plugin dependency in its descriptor. This is not an execution order.](../../diagrams/en/pgxui.svg)

[Open the full diagram](../../diagrams/en/pgxui.svg) · [Editable Mermaid source](../../diagrams/en/pgxui.mmd)

A solid line identifies a module declared by this plugin and its Unreal type; a dotted line identifies an enabled plugin dependency. These are not calls or a startup sequence.

| Module | Unreal type | Declared phase |
|---|---|---|
| `PGXUIRuntime` | Runtime | Default |
| `PGXUIEditor` | Editor | Default |

Plugin dependencies: `PGXCore`.

## Scope and limits

Does not automatically instantiate or present UMG widgets.

## Entry points

Paths are relative to the project or source-package root:

- `UPGXUISubsystem` — `Plugins/PGXUI/Source/PGXUIRuntime/Public/PGXUISubsystem.h`.
- `UPGXUIBlueprintLibrary` — `Plugins/PGXUI/Source/PGXUIRuntime/Public/PGXUIBlueprintLibrary.h`.
- `UPGXUITestUtility` — `Plugins/PGXUI/Source/PGXUIRuntime/Public/PGXUITestUtility.h`.

Detailed API reference: [PGXUI](../../../ai/plugins/PGXUI.md). The package descriptor is `Plugins/PGXUI/PGXUI.uplugin`.
