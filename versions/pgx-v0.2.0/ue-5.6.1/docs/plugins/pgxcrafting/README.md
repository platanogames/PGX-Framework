# PGXCrafting

**English** · [Español](README.es.md) · [Plugin catalog](../catalog.md)

Recipe registry, validation, simulation and job lifecycle.

## Architecture: modules and dependencies

![PGXCrafting: 2 declared modules and 1 enabled plugin dependency in its descriptor. This is not an execution order.](../../diagrams/en/pgxcrafting.svg)

[Open the full diagram](../../diagrams/en/pgxcrafting.svg) · [Editable Mermaid source](../../diagrams/en/pgxcrafting.mmd)

A solid line identifies a module declared by this plugin and its Unreal type; a dotted line identifies an enabled plugin dependency. These are not calls or a startup sequence.

| Module | Unreal type | Declared phase |
|---|---|---|
| `PGXCraftingRuntime` | Runtime | Default |
| `PGXCraftingEditor` | Editor | Default |

Plugin dependencies: `PGXCore`.

## Scope and limits

Does not mutate inventory or produce gameplay outputs.

## Entry points

Paths are relative to the project or source-package root:

- `UPGXCraftingSubsystem` — `Plugins/PGXCrafting/Source/PGXCraftingRuntime/Public/PGXCraftingSubsystem.h`.
- `UPGXCraftingBlueprintLibrary` — `Plugins/PGXCrafting/Source/PGXCraftingRuntime/Public/PGXCraftingBlueprintLibrary.h`.

Detailed API reference: [PGXCrafting](../../../ai/plugins/PGXCrafting.md). The package descriptor is `Plugins/PGXCrafting/PGXCrafting.uplugin`.
