# PGXSave

**English** · [Español](README.es.md) · [Plugin catalog](../catalog.md)

Slots, domains, async save/load, serialization, backup, versioning, migrations and storage providers.

## Architecture: modules and dependencies

![PGXSave: 2 declared modules and 1 enabled plugin dependency in its descriptor. This is not an execution order.](../../diagrams/en/pgxsave.svg)

[Open the full diagram](../../diagrams/en/pgxsave.svg) · [Editable Mermaid source](../../diagrams/en/pgxsave.mmd)

A solid line identifies a module declared by this plugin and its Unreal type; a dotted line identifies an enabled plugin dependency. These are not calls or a startup sequence.

| Module | Unreal type | Declared phase |
|---|---|---|
| `PGXSaveRuntime` | Runtime | Default |
| `PGXSaveNodes` | UncookedOnly | Default |

Plugin dependencies: `PGXCore`.

## Scope and limits

Project-specific data compatibility remains the integrator's responsibility.

## Entry points

Paths are relative to the project or source-package root:

- `UPGXSaveSubsystem` — `Plugins/PGXSave/Source/PGXSaveRuntime/Public/PGXSaveSubsystem.h`.
- `UPGXSaveBlueprintLibrary` — `Plugins/PGXSave/Source/PGXSaveRuntime/Public/PGXSaveBlueprintLibrary.h`.
- `UPGXSaveTestUtility` — `Plugins/PGXSave/Source/PGXSaveRuntime/Public/PGXSaveTestUtility.h`.

## PGX Save: changing a value is not saving a game

The demo updates a value in memory. An explicit context and slot operation asks PGXSave to persist it through a provider. On reopening, the counter is read only after loading a usable save and domain.

![The demo updates a value in memory. An explicit context and slot operation asks PGXSave to persist it through a provider. On reopening, the counter is read only after loading a usable save and domain.](../../diagrams/en/save-memoria-persistencia.svg)

[Open the full diagram](../../diagrams/en/save-memoria-persistencia.svg) · [Editable Mermaid source](../../diagrams/en/save-memoria-persistencia.mmd)

## Demo: when does an interaction count?

The demo chooses the next number, GameFlow validates the state and Save persists the data. The counter is confirmed only when saving succeeds. On failure it restores the prior value and requests the previous state when applicable.

![The demo chooses the next number, GameFlow validates the state and Save persists the data. The counter is confirmed only when saving succeeds. On failure it restores the prior value and requests the previous state when applicable.](../../diagrams/en/demo-contador.svg)

[Open the full diagram](../../diagrams/en/demo-contador.svg) · [Editable Mermaid source](../../diagrams/en/demo-contador.mmd)

Detailed API reference: [PGXSave](../../../ai/plugins/PGXSave.md). The package descriptor is `Plugins/PGXSave/PGXSave.uplugin`.
