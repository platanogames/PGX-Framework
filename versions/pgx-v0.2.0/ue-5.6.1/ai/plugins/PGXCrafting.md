# PGXCrafting — AI Plugin Reference

## 1. Scope & Non-Goals

- **Implemented responsibility:** Recipe definition registry, input/requirement validation, dry-run crafting simulation, and crafting job lifecycle tracking.
- **Non-goals:** Does **not** mutate `PGXInventory` directly, consume external items, or spawn physical gameplay outputs—your game bridges crafting completion to inventory/spawning.

## 2. Modules & Dependencies

![PGXCrafting: 2 declared modules and 1 enabled plugin dependency in its descriptor. This is not an execution order.](../../docs/diagrams/en/pgxcrafting.svg)

[Open the full diagram](../../docs/diagrams/en/pgxcrafting.svg) · [Editable Mermaid source](../../docs/diagrams/en/pgxcrafting.mmd)

Plugin guides: [English](../../docs/plugins/pgxcrafting/README.md) · [Español](../../docs/plugins/pgxcrafting/README.es.md).


- **Descriptor:** `Plugins/PGXCrafting/PGXCrafting.uplugin` (version `0.0.1`, maturity group: `Functional previews`).
- **Runtime modules:** `PGXCraftingRuntime`.
- **Editor / tooling modules:** `PGXCraftingEditor` (`Editor`).
- **Plugin dependencies:** `PGXCore`.
- **PGX module dependencies:** `PGXCoreRuntime` (runtime), `PGXCoreEditor` (editor).

## 3. Verified Entry Points

- **Subsystem:** `UPGXCraftingSubsystem` (`Plugins/PGXCrafting/Source/PGXCraftingRuntime/Public/PGXCraftingSubsystem.h`).
- **Data Asset & Types:** `UPGXRecipeDefinition`, `FPGXCraftRequest`, `FPGXCraftingChangeEvent`, `FPGXCraftingResult` (`Plugins/PGXCrafting/Source/PGXCraftingRuntime/Public/PGXCraftingTypes.h`).
- **Blueprint Library:** `UPGXCraftingBlueprintLibrary` (`Plugins/PGXCrafting/Source/PGXCraftingRuntime/Public/PGXCraftingBlueprintLibrary.h`).
- **Editor Inspector:** `SPGXCraftingInspector` (`Plugins/PGXCrafting/Source/PGXCraftingEditor/Public/Inspector/SPGXCraftingInspector.h`).

## 4. Extension Contracts

- **Recipes:** Author `UPGXRecipeDefinition` Data Assets with Gameplay Tags for inputs, outputs, stations, and durations, then register them with `UPGXCraftingSubsystem`.
- **Event bridge:** Observe `FPGXCraftingChangeEvent` (or `PGXCore` messages) in your game layer to deduct ingredients from `PGXInventory` and grant crafted items atomically.
- **Gameplay Tag prefixes:** `PGX.Crafting`.

## 5. Maturity & Known Limits

- **Maturity group:** Functional previews (`7` public headers).
- **Preview limits:** Decoupled from `PGXInventory` by design (no sibling runtime dependency); does not persist active crafting queues automatically without game-layer `PGXSave` integration.

## 6. Minimal Usage Pattern

1. Add `PGXCraftingRuntime` to `.Build.cs` and author `UPGXRecipeDefinition` assets.
2. Resolve `UPGXCraftingSubsystem` via `FPGXSubsystemResolver::GetGISubsystem<UPGXCraftingSubsystem>(World)`.
3. Validate and submit a `FPGXCraftRequest`, verify `FPGXCraftingResult`, and reconcile actual item transfers in your game layer upon job completion.

## 7. Verification & Tests

- **Declared automation tests:** `14` tests under `PGX.Crafting`.
- **Command:** `Automation RunTests PGX.Crafting; Quit`.

## 8. Common AI Agent Pitfalls

- Expecting `UPGXCraftingSubsystem` to reach into `UPGXInventoryComponent` and remove ingredients automatically.
- Adding a direct `.Build.cs` dependency from `PGXCraftingRuntime` to `PGXInventoryRuntime` (violates inward-Core-only rule).
- Calling crafting methods on an uninitialized subsystem or ignoring active timer/job teardown during world shutdown.
