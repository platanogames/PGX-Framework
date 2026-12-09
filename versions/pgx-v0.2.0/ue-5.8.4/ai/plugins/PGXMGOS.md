# PGXMGOS — AI Plugin Reference

## 1. Scope & Non-Goals

- **Implemented responsibility:** Memory and Garbage Collection Observation System—GC cycle observation, memory snapshots, baselines, class health tracking, and memory incident reporting.
- **Non-goals:** Observation does not replace Unreal Insights, LLM, or platform memory profilers, and does not automatically fix object leaks or depend on gameplay/audio plugins.

## 2. Modules & Dependencies

![PGXMGOS: 2 declared modules and 1 enabled plugin dependency in its descriptor. This is not an execution order.](../../docs/diagrams/en/pgxmgos.svg)

[Open the full diagram](../../docs/diagrams/en/pgxmgos.svg) · [Editable Mermaid source](../../docs/diagrams/en/pgxmgos.mmd)

Plugin guides: [English](../../docs/plugins/pgxmgos/README.md) · [Español](../../docs/plugins/pgxmgos/README.es.md).


- **Descriptor:** `Plugins/PGXMGOS/PGXMGOS.uplugin` (version `1.0.0`, maturity group: `Established preview systems`).
- **Runtime modules:** `PGXMGOSRuntime`.
- **Editor / tooling modules:** `PGXMGOSEditor` (`Editor`).
- **Plugin dependencies:** `PGXCore`.
- **PGX module dependencies:** `PGXCoreRuntime` (runtime), `PGXCoreEditor` (editor).

## 3. Verified Entry Points

- **Subsystem:** `UPGXGCObserverSubsystem` (`Plugins/PGXMGOS/Source/PGXMGOSRuntime/Public/PGXGCObserverSubsystem.h`).
- **Configuration & Settings:** `UPGXGCObserverConfig` (`Plugins/PGXMGOS/Source/PGXMGOSRuntime/Public/PGXGCObserverConfig.h`), `UPGXMGOSSettings` (`Plugins/PGXMGOS/Source/PGXMGOSRuntime/Public/PGXMGOSSettings.h`).
- **Blueprint & Types:** `UPGXMGOSBlueprintLibrary`, `Plugins/PGXMGOS/Source/PGXMGOSRuntime/Public/PGXMGOSTypes.h`, `Plugins/PGXMGOS/Source/PGXMGOSRuntime/Public/PGXMGOSDelegates.h`.
- **Editor Inspector:** `SPGXMGOSInspector` (`Plugins/PGXMGOS/Source/PGXMGOSEditor/Public/Inspector/SPGXMGOSInspector.h`).

## 4. Extension Contracts

- **Baselines & thresholds:** Configure watched classes, snapshot intervals, and incident thresholds in `UPGXGCObserverConfig` / `UPGXMGOSSettings`.
- **Observability:** Reports snapshots and incidents through `UPGXGCObserverSubsystem` delegates and `PGXCore` observability (`UPGXObservable`).
- **Gameplay Tag prefixes:** `PGX.MGOS`, `PGX.System`.

## 5. Maturity & Known Limits

- **Maturity group:** Established preview systems (`11` public headers).
- **Preview limits:** Diagnostic observation layer only; non-Shipping console commands and test helpers remain excluded from Shipping targets.

## 6. Minimal Usage Pattern

1. Add `PGXMGOSRuntime` to `.Build.cs` and configure `UPGXGCObserverConfig`.
2. Resolve `UPGXGCObserverSubsystem` via `FPGXSubsystemResolver`.
3. Capture a baseline snapshot before a gameplay scenario and inspect class-count deltas or incident callbacks after GC cycles.

## 7. Verification & Tests

- **Declared automation tests:** `8` tests under `PGX.MGOS`.
- **Command:** `Automation RunTests PGX.MGOS; Quit`.

## 8. Common AI Agent Pitfalls

- Leaving GC delegate hooks bound after `Deinitialize()` in Multi-PIE or standalone test worlds.
- Treating MGOS snapshot deltas as a substitute for full engine profiling (`Unreal Insights` / `memreport`) when diagnosing native allocations.
- Exposing MGOS debug console commands unconditionally in Shipping builds instead of guarding with `#if !UE_BUILD_SHIPPING`.
