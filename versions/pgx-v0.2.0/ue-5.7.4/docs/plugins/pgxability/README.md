# PGXAbility

**English** · [Español](README.es.md) · [Plugin catalog](../catalog.md)

Experimental Gameplay Ability System facades for abilities, attributes and effects.

## Architecture: modules and dependencies

![PGXAbility: 2 declared modules and 2 enabled plugin dependencies in its descriptor. This is not an execution order.](../../diagrams/en/pgxability.svg)

[Open the full diagram](../../diagrams/en/pgxability.svg) · [Editable Mermaid source](../../diagrams/en/pgxability.mmd)

A solid line identifies a module declared by this plugin and its Unreal type; a dotted line identifies an enabled plugin dependency. These are not calls or a startup sequence.

| Module | Unreal type | Declared phase |
|---|---|---|
| `PGXAbilityRuntime` | Runtime | Default |
| `PGXAbilityEditor` | Editor | Default |

Plugin dependencies: `PGXCore`, `GameplayAbilities`.

## Scope and limits

Projects own ActorInfo and replication setup.

## Entry points

Paths are relative to the project or source-package root:

- `UPGXAbilitySubsystem` — `Plugins/PGXAbility/Source/PGXAbilityRuntime/Public/PGXAbilitySubsystem.h`.
- `UPGXAbilityComponent` — `Plugins/PGXAbility/Source/PGXAbilityRuntime/Public/PGXAbilityComponent.h`.
- `UPGXAbilityBlueprintLibrary` — `Plugins/PGXAbility/Source/PGXAbilityRuntime/Public/PGXAbilityBlueprintLibrary.h`.

Detailed API reference: [PGXAbility](../../../ai/plugins/PGXAbility.md). The package descriptor is `Plugins/PGXAbility/PGXAbility.uplugin`.
