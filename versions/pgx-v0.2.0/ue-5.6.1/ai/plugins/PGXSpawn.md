# PGXSpawn — AI Plugin Reference

## 1. Scope & Non-Goals

- **Implemented responsibility:** Data-driven actor spawning, actor pooling/reuse, spawn request lifecycle handles, concurrent-count budgets, and wave bookkeeping.
- **Non-goals:** Volume registration, advanced spatial spawn-point selection, and several wave conditions remain incomplete in this preview.

## 2. Modules & Dependencies

![PGXSpawn: 2 declared modules and 1 enabled plugin dependency in its descriptor. This is not an execution order.](../../docs/diagrams/en/pgxspawn.svg)

[Open the full diagram](../../docs/diagrams/en/pgxspawn.svg) · [Editable Mermaid source](../../docs/diagrams/en/pgxspawn.mmd)

Plugin guides: [English](../../docs/plugins/pgxspawn/README.md) · [Español](../../docs/plugins/pgxspawn/README.es.md).


- **Descriptor:** `Plugins/PGXSpawn/PGXSpawn.uplugin` (version `0.0.1`, maturity group: `Functional previews`).
- **Runtime modules:** `PGXSpawnRuntime`.
- **Editor / tooling modules:** `PGXSpawnEditor` (`Editor`).
- **Plugin dependencies:** `PGXCore`.
- **PGX module dependencies:** `PGXCoreRuntime` (runtime), `PGXCoreEditor` (editor).

## 3. Verified Entry Points

- **Subsystem:** `UPGXSpawnSubsystem` (`Plugins/PGXSpawn/Source/PGXSpawnRuntime/Public/PGXSpawnSubsystem.h`).
- **Configuration & Waves:** `UPGXSpawnConfig` (`Plugins/PGXSpawn/Source/PGXSpawnRuntime/Public/PGXSpawnConfig.h`), `UPGXWaveDefinition` (`Plugins/PGXSpawn/Source/PGXSpawnRuntime/Public/PGXWaveDefinition.h`), `UPGXSpawnSettings`.
- **World Placement & Blueprint:** `Plugins/PGXSpawn/Source/PGXSpawnRuntime/Public/PGXSpawnPoint.h`, `Plugins/PGXSpawn/Source/PGXSpawnRuntime/Public/PGXSpawnVolume.h`, `UPGXSpawnBlueprintLibrary` (`Plugins/PGXSpawn/Source/PGXSpawnRuntime/Public/UPGXSpawnBlueprintLibrary.h`).
- **Types:** `FPGXSpawnRequest`, `FPGXSpawnRequestHandle`, `FPGXSpawnResult`, `FPGXSpawnLifecycleEvent`, `FPGXSpawnChangeEvent` (`Plugins/PGXSpawn/Source/PGXSpawnRuntime/Public/PGXSpawnTypes.h`).
- **Editor Inspector:** `SPGXSpawnInspector` (`Plugins/PGXSpawn/Source/PGXSpawnEditor/Public/Inspector/SPGXSpawnInspector.h`).

## 4. Extension Contracts

- **Poolable actors:** Implement `UPGXPoolable` (`PGXCore`) on actors reused by `PGXSpawn` so reset/acquire/release hooks fire cleanly (pooled actors are teleported before re-enabling collision).
- **Waves & budgets:** Author `UPGXWaveDefinition` and `UPGXSpawnConfig` to enforce concurrent actor caps and wave progression.
- **Gameplay Tag prefixes:** `PGX.Spawn`.

## 5. Maturity & Known Limits

- **Maturity group:** Functional previews (`11` public headers).
- **Preview limits:** Automatic spawn-volume registration, terrain/navmesh spawn-point selection, and several conditional wave predicates remain incomplete; verify your target spawn placement flow explicitly.

## 6. Minimal Usage Pattern

1. Add `PGXSpawnRuntime` to `.Build.cs` and configure `UPGXSpawnConfig` (plus `UPGXWaveDefinition` if using waves).
2. Resolve `UPGXSpawnSubsystem` via `FPGXSubsystemResolver`.
3. Submit a `FPGXSpawnRequest`, check `FPGXSpawnResult` and handle validity, and release spawned actors back through the subsystem rather than calling raw `Destroy()` when pooling is enabled.

## 7. Verification & Tests

- **Declared automation tests:** `33` tests under `PGX.Spawn`.
- **Command:** `Automation RunTests PGX.Spawn; Quit`.

## 8. Common AI Agent Pitfalls

- Including `PGXSpawnBlueprintLibrary.h` instead of the actual public header filename `UPGXSpawnBlueprintLibrary.h`.
- Re-enabling collision on pooled actors before teleporting them to their new spawn transform (causes spurious overlap callbacks at the old pool location).
- Assuming an actor that destroys itself inside `BeginPlay()` still holds a valid spawn handle or forgetting budget cleanup (verified against leaks in stabilization tests).
- Relying on unimplemented spawn-volume auto-discovery instead of supplying explicit valid transforms or spawn points.
