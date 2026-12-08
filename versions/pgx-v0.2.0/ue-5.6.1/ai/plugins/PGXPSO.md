# PGXPSO — AI Plugin Reference

## 1. Scope & Non-Goals

- **Implemented responsibility:** Data-driven Pipeline State Object (PSO) warm-up, batching, deduplication, recording/export, and contextual activation coordinated with loading/game flow.
- **Non-goals:** Does not replace platform shader cooking or guarantee stutter-free GPU execution across all graphics drivers without project-specific validation.

## 2. Modules & Dependencies

![PGXPSO: 2 declared modules and 1 enabled plugin dependency in its descriptor. This is not an execution order.](../../docs/diagrams/en/pgxpso.svg)

[Open the full diagram](../../docs/diagrams/en/pgxpso.svg) · [Editable Mermaid source](../../docs/diagrams/en/pgxpso.mmd)

Plugin guides: [English](../../docs/plugins/pgxpso/README.md) · [Español](../../docs/plugins/pgxpso/README.es.md).


- **Descriptor:** `Plugins/PGXPSO/PGXPSO.uplugin` (version `2.0.0`, maturity group: `Established preview systems`).
- **Runtime modules:** `PGXPSORuntime`.
- **Editor / tooling modules:** `PGXPSOEditor` (`Editor`).
- **Plugin dependencies:** `PGXCore`.
- **PGX module dependencies:** `PGXCoreRuntime` (runtime), `PGXCoreEditor` (editor).

## 3. Verified Entry Points

- **Subsystem:** `UPGXPSOSubsystem` (`Plugins/PGXPSO/Source/PGXPSORuntime/Public/PGXPSOSubsystem.h`).
- **Configuration & Settings:** `UPGXPSOWarmUpConfig` (`Plugins/PGXPSO/Source/PGXPSORuntime/Public/PGXPSOWarmUpConfig.h`), `UPGXPSOSettings` (`Plugins/PGXPSO/Source/PGXPSORuntime/Public/PGXPSOSettings.h`).
- **Blueprint & Types:** `UPGXPSOBlueprintLibrary`, `Plugins/PGXPSO/Source/PGXPSORuntime/Public/PGXPSOTypes.h`, `Plugins/PGXPSO/Source/PGXPSORuntime/Public/PGXPSODelegates.h`.
- **Editor Inspector:** `SPGXPSOPanel` (`Plugins/PGXPSO/Source/PGXPSOEditor/Public/Inspector/SPGXPSOPanel.h`).

## 4. Extension Contracts

- **Data-driven warm-up:** Author `UPGXPSOWarmUpConfig` assets describing contextual PSO warm-up sets and batch budgets.
- **Core message bridge:** Subscribes to `PGXGameFlow` context changes and emits warm-up progress/completion through `PGXCore` messages so `PGXLoading` can present accurate progress without direct module coupling.
- **Gameplay Tag prefixes:** `PGX.Loading`, `PGX.PSO`.

## 5. Maturity & Known Limits

- **Maturity group:** Established preview systems (`11` public headers).
- **Preview limits:** Platform-specific shader/RHI pipelines and packaged runtime behavior require project validation. Headless/dedicated-server and `-NullRHI` runs are guarded to no-op cleanly without crashing.

## 6. Minimal Usage Pattern

1. Add `PGXPSORuntime` to `.Build.cs` and author `UPGXPSOWarmUpConfig` assets mapped to flow/loading tags.
2. Resolve `UPGXPSOSubsystem` via `FPGXSubsystemResolver::GetGISubsystem<UPGXPSOSubsystem>(World)`.
3. Trigger contextual warm-up directly or via `PGXCore` bridge messages during loading transitions, observing completion delegates or `PGX.PSO.*` messages.

## 7. Verification & Tests

- **Declared automation tests:** `17` tests under `PGX.PSO`.
- **Command:** `Automation RunTests PGX.PSO; Quit`.

## 8. Common AI Agent Pitfalls

- Assuming RHI/shader pipelines are active in `-NullRHI` or dedicated-server automation runs (guard GPU expectations).
- Breaking Multi-PIE pause/resume reference counting when testing multiple PIE instances simultaneously.
- Assuming UE 5.6 / 5.7 / 5.8 skeletal vertex factory types are identical without checking engine-version guards in `PGXPSORuntime`.
- Directly coupling `PGXPSORuntime` to `PGXLoadingRuntime` instead of coordinating via `PGXCore` messages.
