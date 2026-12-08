# PGXColony

**English** · [Español](README.es.md) · [Plugin catalog](../catalog.md)

Survivor registry, handles, configuration and tags.

## Architecture: modules and dependencies

![PGXColony: 1 declared module and 1 enabled plugin dependency in its descriptor. This is not an execution order.](../../diagrams/en/pgxcolony.svg)

[Open the full diagram](../../diagrams/en/pgxcolony.svg) · [Editable Mermaid source](../../diagrams/en/pgxcolony.mmd)

A solid line identifies a module declared by this plugin and its Unreal type; a dotted line identifies an enabled plugin dependency. These are not calls or a startup sequence.

| Module | Unreal type | Declared phase |
|---|---|---|
| `PGXColonyRuntime` | Runtime | Default |

Plugin dependencies: `PGXCore`.

## Scope and limits

No settlement simulation, policy, needs or jobs.

## Entry points

Paths are relative to the project or source-package root:

- `UPGXColonySubsystem` — `Plugins/PGXColony/Source/PGXColonyRuntime/Public/PGXColonySubsystem.h`.
- `UPGXColonyTestUtility` — `Plugins/PGXColony/Source/PGXColonyRuntime/Public/PGXColonyTestUtility.h`.
- `UPGXColonySettings` — `Plugins/PGXColony/Source/PGXColonyRuntime/Public/PGXColonySettings.h`.

Detailed API reference: [PGXColony](../../../ai/plugins/PGXColony.md). The package descriptor is `Plugins/PGXColony/PGXColony.uplugin`.
