# PGXEnvironment

**English** · [Español](README.es.md) · [Plugin catalog](../catalog.md)

Zones, authored seeds, thresholds, severity and modifiers.

## Architecture: modules and dependencies

![PGXEnvironment: 1 declared module and 1 enabled plugin dependency in its descriptor. This is not an execution order.](../../diagrams/en/pgxenvironment.svg)

[Open the full diagram](../../diagrams/en/pgxenvironment.svg) · [Editable Mermaid source](../../diagrams/en/pgxenvironment.mmd)

A solid line identifies a module declared by this plugin and its Unreal type; a dotted line identifies an enabled plugin dependency. These are not calls or a startup sequence.

| Module | Unreal type | Declared phase |
|---|---|---|
| `PGXEnvironmentRuntime` | Runtime | Default |

Plugin dependencies: `PGXCore`.

## Scope and limits

Limited editor and Blueprint facade coverage.

## Entry points

Paths are relative to the project or source-package root:

- `UPGXEnvironmentSubsystem` — `Plugins/PGXEnvironment/Source/PGXEnvironmentRuntime/Public/PGXEnvironmentSubsystem.h`.
- `UPGXEnvironmentBlueprintLibrary` — `Plugins/PGXEnvironment/Source/PGXEnvironmentRuntime/Public/PGXEnvironmentBlueprintLibrary.h`.
- `UPGXEnvironmentTestUtility` — `Plugins/PGXEnvironment/Source/PGXEnvironmentRuntime/Public/PGXEnvironmentTestUtility.h`.

Detailed API reference: [PGXEnvironment](../../../ai/plugins/PGXEnvironment.md). The package descriptor is `Plugins/PGXEnvironment/PGXEnvironment.uplugin`.
