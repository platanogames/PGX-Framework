# PGXVehicles

**English** · [Español](README.es.md) · [Plugin catalog](../catalog.md)

Vehicle registry and claim, park, refuel and repair state operations.

## Architecture: modules and dependencies

![PGXVehicles: 2 declared modules and 1 enabled plugin dependency in its descriptor. This is not an execution order.](../../diagrams/en/pgxvehicles.svg)

[Open the full diagram](../../diagrams/en/pgxvehicles.svg) · [Editable Mermaid source](../../diagrams/en/pgxvehicles.mmd)

A solid line identifies a module declared by this plugin and its Unreal type; a dotted line identifies an enabled plugin dependency. These are not calls or a startup sequence.

| Module | Unreal type | Declared phase |
|---|---|---|
| `PGXVehiclesRuntime` | Runtime | Default |
| `PGXVehiclesEditor` | Editor | Default |

Plugin dependencies: `PGXCore`.

## Scope and limits

No vehicle physics, driving or world binding.

## Entry points

Paths are relative to the project or source-package root:

- `UPGXVehiclesSubsystem` — `Plugins/PGXVehicles/Source/PGXVehiclesRuntime/Public/PGXVehiclesSubsystem.h`.

Detailed API reference: [PGXVehicles](../../../ai/plugins/PGXVehicles.md). The package descriptor is `Plugins/PGXVehicles/PGXVehicles.uplugin`.
