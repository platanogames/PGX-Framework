# PGXInteraction

**English** · [Español](README.es.md) · [Plugin catalog](../catalog.md)

Explicit target registry, selection, prompt snapshots and action lifecycle.

## Architecture: modules and dependencies

![PGXInteraction: 2 declared modules and 1 enabled plugin dependency in its descriptor. This is not an execution order.](../../diagrams/en/pgxinteraction.svg)

[Open the full diagram](../../diagrams/en/pgxinteraction.svg) · [Editable Mermaid source](../../diagrams/en/pgxinteraction.mmd)

A solid line identifies a module declared by this plugin and its Unreal type; a dotted line identifies an enabled plugin dependency. These are not calls or a startup sequence.

| Module | Unreal type | Declared phase |
|---|---|---|
| `PGXInteractionRuntime` | Runtime | Default |
| `PGXInteractionEditor` | Editor | Default |

Plugin dependencies: `PGXCore`.

## Scope and limits

No automatic trace or overlap detector.

## Entry points

Paths are relative to the project or source-package root:

- `UPGXInteractionComponent` — `Plugins/PGXInteraction/Source/PGXInteractionRuntime/Public/PGXInteractionComponent.h`.
- `UPGXInteractionBlueprintLibrary` — `Plugins/PGXInteraction/Source/PGXInteractionRuntime/Public/PGXInteractionBlueprintLibrary.h`.

Detailed API reference: [PGXInteraction](../../../ai/plugins/PGXInteraction.md). The package descriptor is `Plugins/PGXInteraction/PGXInteraction.uplugin`.
