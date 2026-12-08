# PGXPSO

**English** · [Español](README.es.md) · [Plugin catalog](../catalog.md)

Data-driven PSO warm-up, batching, deduplication, recording/export and contextual activation.

## Architecture: modules and dependencies

![PGXPSO: 2 declared modules and 1 enabled plugin dependency in its descriptor. This is not an execution order.](../../diagrams/en/pgxpso.svg)

[Open the full diagram](../../diagrams/en/pgxpso.svg) · [Editable Mermaid source](../../diagrams/en/pgxpso.mmd)

A solid line identifies a module declared by this plugin and its Unreal type; a dotted line identifies an enabled plugin dependency. These are not calls or a startup sequence.

| Module | Unreal type | Declared phase |
|---|---|---|
| `PGXPSORuntime` | Runtime | Default |
| `PGXPSOEditor` | Editor | Default |

Plugin dependencies: `PGXCore`.

## Scope and limits

Platform-specific pipelines require project validation.

## Entry points

Paths are relative to the project or source-package root:

- `UPGXPSOSubsystem` — `Plugins/PGXPSO/Source/PGXPSORuntime/Public/PGXPSOSubsystem.h`.
- `UPGXPSOBlueprintLibrary` — `Plugins/PGXPSO/Source/PGXPSORuntime/Public/PGXPSOBlueprintLibrary.h`.
- `UPGXPSOTestUtility` — `Plugins/PGXPSO/Source/PGXPSORuntime/Public/PGXPSOTestUtility.h`.

Detailed API reference: [PGXPSO](../../../ai/plugins/PGXPSO.md). The package descriptor is `Plugins/PGXPSO/PGXPSO.uplugin`.
