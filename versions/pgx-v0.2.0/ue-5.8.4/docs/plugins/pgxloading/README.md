# PGXLoading

**English** · [Español](README.es.md) · [Plugin catalog](../catalog.md)

Loading presentation, visual strategies, level flow, streaming and progress.

## Architecture: modules and dependencies

![PGXLoading: 2 declared modules and 1 enabled plugin dependency in its descriptor. This is not an execution order.](../../diagrams/en/pgxloading.svg)

[Open the full diagram](../../diagrams/en/pgxloading.svg) · [Editable Mermaid source](../../diagrams/en/pgxloading.mmd)

A solid line identifies a module declared by this plugin and its Unreal type; a dotted line identifies an enabled plugin dependency. These are not calls or a startup sequence.

| Module | Unreal type | Declared phase |
|---|---|---|
| `PGXLoadingRuntime` | Runtime | Default |
| `PGXLoadingEditor` | Editor | Default |

Plugin dependencies: `PGXCore`.

## Scope and limits

Packaged-target coverage remains open.

## Entry points

Paths are relative to the project or source-package root:

- `UPGXLevelFlowSubsystem` — `Plugins/PGXLoading/Source/PGXLoadingRuntime/Public/PGXLevelFlowSubsystem.h`.
- `UPGXLoadingSubsystem` — `Plugins/PGXLoading/Source/PGXLoadingRuntime/Public/PGXLoadingSubsystem.h`.
- `UPGXLevelFlowBlueprintLibrary` — `Plugins/PGXLoading/Source/PGXLoadingRuntime/Public/PGXLevelFlowBlueprintLibrary.h`.

Detailed API reference: [PGXLoading](../../../ai/plugins/PGXLoading.md). The package descriptor is `Plugins/PGXLoading/PGXLoading.uplugin`.
