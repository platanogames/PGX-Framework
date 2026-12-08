# PGXMGOS

**English** · [Español](README.es.md) · [Plugin catalog](../catalog.md)

Garbage-collection observation, snapshots, baselines, class health and incidents.

## Architecture: modules and dependencies

![PGXMGOS: 2 declared modules and 1 enabled plugin dependency in its descriptor. This is not an execution order.](../../diagrams/en/pgxmgos.svg)

[Open the full diagram](../../diagrams/en/pgxmgos.svg) · [Editable Mermaid source](../../diagrams/en/pgxmgos.mmd)

A solid line identifies a module declared by this plugin and its Unreal type; a dotted line identifies an enabled plugin dependency. These are not calls or a startup sequence.

| Module | Unreal type | Declared phase |
|---|---|---|
| `PGXMGOSRuntime` | Runtime | Default |
| `PGXMGOSEditor` | Editor | Default |

Plugin dependencies: `PGXCore`.

## Scope and limits

Observation does not replace engine profiling.

## Entry points

Paths are relative to the project or source-package root:

- `UPGXGCObserverSubsystem` — `Plugins/PGXMGOS/Source/PGXMGOSRuntime/Public/PGXGCObserverSubsystem.h`.
- `UPGXMGOSBlueprintLibrary` — `Plugins/PGXMGOS/Source/PGXMGOSRuntime/Public/PGXMGOSBlueprintLibrary.h`.
- `UPGXMGOSTestUtility` — `Plugins/PGXMGOS/Source/PGXMGOSRuntime/Public/PGXMGOSTestUtility.h`.

Detailed API reference: [PGXMGOS](../../../ai/plugins/PGXMGOS.md). The package descriptor is `Plugins/PGXMGOS/PGXMGOS.uplugin`.
