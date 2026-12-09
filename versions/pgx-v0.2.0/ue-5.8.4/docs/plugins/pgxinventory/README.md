# PGXInventory

**English** · [Español](README.es.md) · [Plugin catalog](../catalog.md)

Component-based add/remove/stack/transfer with slot and weight limits.

## Architecture: modules and dependencies

![PGXInventory: 2 declared modules and 1 enabled plugin dependency in its descriptor. This is not an execution order.](../../diagrams/en/pgxinventory.svg)

[Open the full diagram](../../diagrams/en/pgxinventory.svg) · [Editable Mermaid source](../../diagrams/en/pgxinventory.mmd)

A solid line identifies a module declared by this plugin and its Unreal type; a dotted line identifies an enabled plugin dependency. These are not calls or a startup sequence.

| Module | Unreal type | Declared phase |
|---|---|---|
| `PGXInventoryRuntime` | Runtime | Default |
| `PGXInventoryEditor` | Editor | PostEngineInit |

Plugin dependencies: `PGXCore`.

## Scope and limits

No persistence, replication, equipment or global coordination.

## Entry points

Paths are relative to the project or source-package root:

- `UPGXInventorySubsystem` — `Plugins/PGXInventory/Source/PGXInventoryRuntime/Public/PGXInventorySubsystem.h`.
- `UPGXInventoryComponent` — `Plugins/PGXInventory/Source/PGXInventoryRuntime/Public/PGXInventoryComponent.h`.
- `UPGXInventoryBlueprintLibrary` — `Plugins/PGXInventory/Source/PGXInventoryRuntime/Public/PGXInventoryBlueprintLibrary.h`.

Detailed API reference: [PGXInventory](../../../ai/plugins/PGXInventory.md). The package descriptor is `Plugins/PGXInventory/PGXInventory.uplugin`.
