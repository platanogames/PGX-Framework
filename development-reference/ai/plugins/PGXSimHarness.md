# PGXSimHarness — AI Plugin Reference

## 1. Scope & Non-Goals

- **Implemented responsibility:** Editor verification and simulation harness—scenario fixtures, honest pass/partial/missing coverage reporting, demo population, descriptor dependency validation, and visual/editor diagnostic panels.
- **Non-goals:** A diagnostic and verification tool only; passing harness scenarios does **not** prove that every preview plugin is feature-complete or production-ready. Never linked into runtime Game/Shipping targets.

## 2. Modules & Dependencies

![PGXSimHarness: 1 declared module and 21 enabled plugin dependencies in its descriptor. This is not an execution order.](../../docs/diagrams/en/pgxsimharness.svg)

[Open the full diagram](../../docs/diagrams/en/pgxsimharness.svg) · [Editable Mermaid source](../../docs/diagrams/en/pgxsimharness.mmd)

Plugin guides: [English](../../docs/plugins/pgxsimharness/README.md) · [Español](../../docs/plugins/pgxsimharness/README.es.md).


- **Descriptor:** `Plugins/PGXSimHarness/PGXSimHarness.uplugin` (version `0.1.0`, maturity group: `Editor and verification tools`).
- **Runtime modules:** none.
- **Editor / tooling modules:** `PGXSimHarnessEditor` (`Editor`).
- **Plugin dependencies:** `PGXAI`, `PGXAbility`, `PGXAudio`, `PGXCamera`, `PGXColony`, `PGXCore`, `PGXCrafting`, `PGXDocs`, `PGXEnvironment`, `PGXGameFlow`, `PGXInput`, `PGXInteraction`, `PGXInventory`, `PGXLoading`, `PGXMGOS`, `PGXPSO`, `PGXSave`, `PGXSpawn`, `PGXTrade`, `PGXUI`, `PGXVehicles` (21 plugins).
- **PGX module dependencies:** `PGXCoreEditor` plus the runtime/doc modules of all 21 listed plugins.

## 3. Verified Entry Points

- **Simulation & Coverage:** `Plugins/PGXSimHarness/Source/PGXSimHarnessEditor/Public/FPGXHarnessSimulation.h`, `Plugins/PGXSimHarness/Source/PGXSimHarnessEditor/Public/FPGXHarnessCoverage.h`, `Plugins/PGXSimHarness/Source/PGXSimHarnessEditor/Public/FPGXHarnessReport.h`, `Plugins/PGXSimHarness/Source/PGXSimHarnessEditor/Public/FPGXScenarioFixtures.h`.
- **Demo & Visual Helpers:** `Plugins/PGXSimHarness/Source/PGXSimHarnessEditor/Public/PGXDemoPopulator.h`, `Plugins/PGXSimHarness/Source/PGXSimHarnessEditor/Public/PGXDemoRegistry.h`, `Plugins/PGXSimHarness/Source/PGXSimHarnessEditor/Public/FPGXVisualHarness.h`, `Plugins/PGXSimHarness/Source/PGXSimHarnessEditor/Public/Commandlet/PGXDemoAssetGeneratorCommandlet.h`.
- **Lifecycle & Descriptor Validators:** `Plugins/PGXSimHarness/Source/PGXSimHarnessEditor/Public/Utils/FPGXComponentLifecycleHarness.h`, `Plugins/PGXSimHarness/Source/PGXSimHarnessEditor/Public/Utils/FPGXOwnedResourceTracker.h`, `Plugins/PGXSimHarness/Source/PGXSimHarnessEditor/Public/Utils/FPGXPluginDescriptorDependencyValidator.h`.

## 4. Extension Contracts

- **Honest coverage reporting:** Scenarios report explicit `NotApplicable` / `Skipped` states rather than inflating pass counts for unimplemented preview capabilities.
- **Self-contained scenarios:** Scenario fixtures (such as the GameFlow four-state rule test) construct their own local configs rather than mutating or depending on global project rules.
- **Path containment:** Demo asset generation enforces `/Game` path containment and cleans up owned resources through `FPGXOwnedResourceTracker`.
- **Gameplay Tag prefixes:** `PGX.Harness`.

## 5. Maturity & Known Limits

- **Maturity group:** Editor and verification tools (`15` public headers).
- **Preview limits:** Depends on 21 PGX plugins; disable `PGXSimHarness` in projects that only copy a small subset of PGX plugins. Editor-only and NullRHI-guarded for headless automation.

## 6. Minimal Usage Pattern

1. Enable `PGXSimHarness` only when its full set of declared PGX plugin dependencies is enabled (such as in `Samples/PGXDemo`).
2. Run `Automation RunTests PGX.SimHarness; Quit` headless to exercise descriptor dependency validation, lifecycle harnesses, and scenario coverage checks.
3. Inspect `FPGXHarnessCoverage` / `FPGXHarnessReport` for explicit partial/missing coverage rather than reading pass counts alone.

## 7. Verification & Tests

- **Declared automation tests:** `38` tests under `PGX.SimHarness`.
- **Command:** `Automation RunTests PGX.SimHarness; Quit`.

## 8. Common AI Agent Pitfalls

- Enabling `PGXSimHarness` in a minimal game project that does not include all 21 dependent plugins.
- Counting `NotApplicable` or `Skipped` scenario entries as verified `Pass` coverage.
- Letting `FPGXVisualHarness` mutate editor viewport/input state without restoring it on teardown, or failing to guard Slate panels under `-NullRHI`.
- Passing non-`/Game` output paths to `PGXDemoAssetGeneratorCommandlet`.
