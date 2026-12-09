# PGXInventory — AI Plugin Reference

## 1. Scope & Non-Goals

- **Implemented responsibility:** Component-based inventory containers with add, remove, stack, split, and atomic transfer/exchange operations enforcing slot and weight constraints, backed by item definitions and item instances.
- **Non-goals:** Does **not** implement save persistence (`PGXSave`), multiplayer network replication, equipment slots, or global cross-world economy tracking.

## 2. Modules & Dependencies

![PGXInventory: 2 declared modules and 1 enabled plugin dependency in its descriptor. This is not an execution order.](../../docs/diagrams/en/pgxinventory.svg)

[Open the full diagram](../../docs/diagrams/en/pgxinventory.svg) · [Editable Mermaid source](../../docs/diagrams/en/pgxinventory.mmd)

Plugin guides: [English](../../docs/plugins/pgxinventory/README.md) · [Español](../../docs/plugins/pgxinventory/README.es.md).


- **Descriptor:** `Plugins/PGXInventory/PGXInventory.uplugin` (version `0.0.1`, maturity group: `Functional previews`).
- **Runtime modules:** `PGXInventoryRuntime`.
- **Editor / tooling modules:** `PGXInventoryEditor` (`Editor`).
- **Plugin dependencies:** `PGXCore`.
- **PGX module dependencies:** `PGXCoreRuntime` (runtime), `PGXCoreEditor` (editor).

## 3. Verified Entry Points

- **Component & Subsystem:** `UPGXInventoryComponent` (`Plugins/PGXInventory/Source/PGXInventoryRuntime/Public/PGXInventoryComponent.h`), `UPGXInventorySubsystem` (`Plugins/PGXInventory/Source/PGXInventoryRuntime/Public/PGXInventorySubsystem.h`).
- **Items & Containers:** `UPGXItemDefinition` (`Plugins/PGXInventory/Source/PGXInventoryRuntime/Public/PGXItemDefinition.h`), `Plugins/PGXInventory/Source/PGXInventoryRuntime/Public/PGXItemInstance.h`, `Plugins/PGXInventory/Source/PGXInventoryRuntime/Public/PGXContainer.h`.
- **Blueprint & Types:** `UPGXInventoryBlueprintLibrary`, `FPGXInventoryResult`, `FPGXInventoryChangeEvent` (`Plugins/PGXInventory/Source/PGXInventoryRuntime/Public/PGXInventoryTypes.h`).

## 4. Extension Contracts

- **Item archetypes:** Subclass or instantiate `UPGXItemDefinition` (note: `Blueprintable` is inherited from its base Data Asset hierarchy—do not assume missing local specifier means it cannot be subclassed in Blueprints).
- **Atomic transfers:** Use `UPGXInventoryComponent` / `UPGXInventoryBlueprintLibrary` batch and exchange APIs so failed transfers never lose or duplicate items.
- **Gameplay Tag prefixes:** `PGX.Inventory`.

## 5. Maturity & Known Limits

- **Maturity group:** Functional previews (`10` public headers).
- **Preview limits:** Single-process local container state only; projects add their own `PGXSave` domain serialization and Unreal replication layer when needed.

## 6. Minimal Usage Pattern

1. Add `PGXInventoryRuntime` to `.Build.cs` and author `UPGXItemDefinition` Data Assets.
2. Attach `UPGXInventoryComponent` to characters, chests, or vendors and configure slot/weight limits.
3. Perform add/remove/transfer operations through `UPGXInventoryComponent` and inspect `FPGXInventoryResult` plus `FPGXInventoryChangeEvent`.

## 7. Verification & Tests

- **Declared automation tests:** `16` tests under `PGX.Inventory`.
- **Command:** `Automation RunTests PGX.Inventory; Quit`.

## 8. Common AI Agent Pitfalls

- Assuming `UPGXInventoryComponent` automatically persists contents to `PGXSave` or replicates over the network.
- Writing query helpers that mutate internal slot/container state during read-only snapshot inspection.
- Ignoring `FPGXInventoryResult` on partial stack/weight-limit additions or non-atomic multi-step transfers.
- Flagging `UPGXItemDefinition` as non-Blueprintable without checking inherited `UCLASS` specifiers.
