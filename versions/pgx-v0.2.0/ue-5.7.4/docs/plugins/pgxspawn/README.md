# PGXSpawn

**English** · [Español](README.es.md) · [Plugin catalog](../catalog.md)

Actor spawning, pooling, request lifecycle, budgets and spawn-wave bookkeeping.

## Architecture: modules and dependencies

![PGXSpawn: 2 declared modules and 1 enabled plugin dependency in its descriptor. This is not an execution order.](../../diagrams/en/pgxspawn.svg)

[Open the full diagram](../../diagrams/en/pgxspawn.svg) · [Editable Mermaid source](../../diagrams/en/pgxspawn.mmd)

A solid line identifies a module declared by this plugin and its Unreal type; a dotted line identifies an enabled plugin dependency. These are not calls or a startup sequence.

| Module | Unreal type | Declared phase |
|---|---|---|
| `PGXSpawnRuntime` | Runtime | Default |
| `PGXSpawnEditor` | Editor | Default |

Plugin dependencies: `PGXCore`.

## Scope and limits

Volume registration, spawn-point selection and several conditions are incomplete.

## Entry points

Paths are relative to the project or source-package root:

- `UPGXSpawnSubsystem` — `Plugins/PGXSpawn/Source/PGXSpawnRuntime/Public/PGXSpawnSubsystem.h`.
- `UPGXSpawnBlueprintLibrary` — `Plugins/PGXSpawn/Source/PGXSpawnRuntime/Public/UPGXSpawnBlueprintLibrary.h`.
- `UPGXSpawnSettings` — `Plugins/PGXSpawn/Source/PGXSpawnRuntime/Public/PGXSpawnSettings.h`.

Detailed API reference: [PGXSpawn](../../../ai/plugins/PGXSpawn.md). The package descriptor is `Plugins/PGXSpawn/PGXSpawn.uplugin`.
