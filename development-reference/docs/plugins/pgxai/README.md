# PGXAI

**English** · [Español](README.es.md) · [Plugin catalog](../catalog.md)

Agent registry and Behavior Tree dispatch/status.

## Architecture: modules and dependencies

![PGXAI: 2 declared modules and 1 enabled plugin dependency in its descriptor. This is not an execution order.](../../diagrams/en/pgxai.svg)

[Open the full diagram](../../diagrams/en/pgxai.svg) · [Editable Mermaid source](../../diagrams/en/pgxai.mmd)

A solid line identifies a module declared by this plugin and its Unreal type; a dotted line identifies an enabled plugin dependency. These are not calls or a startup sequence.

| Module | Unreal type | Declared phase |
|---|---|---|
| `PGXAIRuntime` | Runtime | Default |
| `PGXAIEditor` | Editor | Default |

Plugin dependencies: `PGXCore`.

## Scope and limits

Perception, planning, state-machine and squad orchestration are not complete.

## Entry points

Paths are relative to the project or source-package root:

- `UPGXAISubsystem` — `Plugins/PGXAI/Source/PGXAIRuntime/Public/PGXAISubsystem.h`.
- `UPGXPerceptionComponent` — `Plugins/PGXAI/Source/PGXAIRuntime/Public/PGXPerceptionComponent.h`.
- `UPGXAIBlueprintLibrary` — `Plugins/PGXAI/Source/PGXAIRuntime/Public/PGXAIBlueprintLibrary.h`.

Detailed API reference: [PGXAI](../../../ai/plugins/PGXAI.md). The package descriptor is `Plugins/PGXAI/PGXAI.uplugin`.
