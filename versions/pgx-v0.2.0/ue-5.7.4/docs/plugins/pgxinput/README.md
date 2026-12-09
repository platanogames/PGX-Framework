# PGXInput

**English** · [Español](README.es.md) · [Plugin catalog](../catalog.md)

Enhanced Input context application, priority/exclusivity, buffering and manual device override.

## Architecture: modules and dependencies

![PGXInput: 2 declared modules and 2 enabled plugin dependencies in its descriptor. This is not an execution order.](../../diagrams/en/pgxinput.svg)

[Open the full diagram](../../diagrams/en/pgxinput.svg) · [Editable Mermaid source](../../diagrams/en/pgxinput.mmd)

A solid line identifies a module declared by this plugin and its Unreal type; a dotted line identifies an enabled plugin dependency. These are not calls or a startup sequence.

| Module | Unreal type | Declared phase |
|---|---|---|
| `PGXInputRuntime` | Runtime | Default |
| `PGXInputEditor` | Editor | Default |

Plugin dependencies: `PGXCore`, `EnhancedInput`.

## Scope and limits

No rebinding or automatic device detection.

## Entry points

Paths are relative to the project or source-package root:

- `UPGXInputDeviceManager` — `Plugins/PGXInput/Source/PGXInputRuntime/Public/PGXInputDeviceManager.h`.
- `UPGXInputSubsystem` — `Plugins/PGXInput/Source/PGXInputRuntime/Public/PGXInputSubsystem.h`.
- `UPGXInputBlueprintLibrary` — `Plugins/PGXInput/Source/PGXInputRuntime/Public/PGXInputBlueprintLibrary.h`.

Detailed API reference: [PGXInput](../../../ai/plugins/PGXInput.md). The package descriptor is `Plugins/PGXInput/PGXInput.uplugin`.
