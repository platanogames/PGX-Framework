# PGXCore

**English** · [Español](README.es.md) · [Plugin catalog](../catalog.md)

Shared types, subsystems, configuration, registry, messages, event handlers, logging, trace, observability, validation and editor primitives.

## Architecture: modules and dependencies

![PGXCore: 5 declared modules and 1 enabled plugin dependency in its descriptor. This is not an execution order.](../../diagrams/en/pgxcore.svg)

[Open the full diagram](../../diagrams/en/pgxcore.svg) · [Editable Mermaid source](../../diagrams/en/pgxcore.mmd)

A solid line identifies a module declared by this plugin and its Unreal type; a dotted line identifies an enabled plugin dependency. These are not calls or a startup sequence.

| Module | Unreal type | Declared phase |
|---|---|---|
| `PGXCoreRuntime` | Runtime | Default |
| `PGXCoreEditor` | Editor | Default |
| `PGXCoreNodes` | UncookedOnly | Default |
| `PGXCoreDeveloper` | DeveloperTool | Default |
| `PGXRegistryEditor` | Editor | Default |

Plugin dependencies: `SlateIM`.

## Scope and limits

Foundation for the selected plugin graph.

## Entry points

Paths are relative to the project or source-package root:

- `UPGXAPIManager` — `Plugins/PGXCore/Source/PGXCoreRuntime/Public/Subsystems/PGXAPIManager.h`.
- `UPGXConfigSubsystem` — `Plugins/PGXCore/Source/PGXCoreRuntime/Public/Subsystems/PGXConfigSubsystem.h`.
- `UPGXCoreTaggedRegistrySubsystem` — `Plugins/PGXCore/Source/PGXCoreRuntime/Public/Subsystems/PGXCoreTaggedRegistrySubsystem.h`.

## Demo: when does an interaction count?

The demo chooses the next number, GameFlow validates the state and Save persists the data. The counter is confirmed only when saving succeeds. On failure it restores the prior value and requests the previous state when applicable.

![The demo chooses the next number, GameFlow validates the state and Save persists the data. The counter is confirmed only when saving succeeds. On failure it restores the prior value and requests the previous state when applicable.](../../diagrams/en/demo-contador.svg)

[Open the full diagram](../../diagrams/en/demo-contador.svg) · [Editable Mermaid source](../../diagrams/en/demo-contador.mmd)

Detailed API reference: [PGXCore](../../../ai/plugins/PGXCore.md). The package descriptor is `Plugins/PGXCore/PGXCore.uplugin`.
