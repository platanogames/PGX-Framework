# PGXSimHarness

**English** · [Español](README.es.md) · [Plugin catalog](../catalog.md)

Editor verification, demo population and partial/missing coverage reporting.

## Architecture: modules and dependencies

![PGXSimHarness: 1 declared module and 21 enabled plugin dependencies in its descriptor. This is not an execution order.](../../diagrams/en/pgxsimharness.svg)

[Open the full diagram](../../diagrams/en/pgxsimharness.svg) · [Editable Mermaid source](../../diagrams/en/pgxsimharness.mmd)

A solid line identifies a module declared by this plugin and its Unreal type; a dotted line identifies an enabled plugin dependency. These are not calls or a startup sequence.

| Module | Unreal type | Declared phase |
|---|---|---|
| `PGXSimHarnessEditor` | Editor | Default |

Plugin dependencies: `PGXCore`, `PGXGameFlow`, `PGXSave`, `PGXPSO`, `PGXLoading`, `PGXMGOS`, `PGXAudio`, `PGXSpawn`, `PGXAI`, `PGXAbility`, `PGXDocs`, `PGXInput`, `PGXUI`, `PGXCamera`, `PGXInteraction`, `PGXInventory`, `PGXColony`, `PGXCrafting`, `PGXEnvironment`, `PGXTrade`, `PGXVehicles`.

## Scope and limits

A diagnostic tool, not proof that every system is complete.

Detailed API reference: [PGXSimHarness](../../../ai/plugins/PGXSimHarness.md). The package descriptor is `Plugins/PGXSimHarness/PGXSimHarness.uplugin`.
