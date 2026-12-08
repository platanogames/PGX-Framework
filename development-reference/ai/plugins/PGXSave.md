# PGXSave — AI Plugin Reference

## 1. Scope & Non-Goals

- **Implemented responsibility:** Save slots, multi-domain save/load, synchronous and asynchronous persistence actions, validated serialization, backup recovery, versioning, migrations, and pluggable storage providers.
- **Non-goals:** Does not provide a remote cloud backend or guarantee project-specific schema migrations without integrator-authored migration steps.

## 2. Modules & Dependencies

![PGXSave: 2 declared modules and 1 enabled plugin dependency in its descriptor. This is not an execution order.](../../docs/diagrams/en/pgxsave.svg)

[Open the full diagram](../../docs/diagrams/en/pgxsave.svg) · [Editable Mermaid source](../../docs/diagrams/en/pgxsave.mmd)

Plugin guides: [English](../../docs/plugins/pgxsave/README.md) · [Español](../../docs/plugins/pgxsave/README.es.md).


- **Descriptor:** `Plugins/PGXSave/PGXSave.uplugin` (version `1.0.0`, maturity group: `Established preview systems`).
- **Runtime modules:** `PGXSaveRuntime`.
- **Editor / tooling modules:** `PGXSaveNodes` (`UncookedOnly` Blueprint graph node).
- **Plugin dependencies:** `PGXCore`.
- **PGX module dependencies:** `PGXCoreRuntime`.

## 3. Verified Entry Points

- **Subsystem:** `UPGXSaveSubsystem` (`Plugins/PGXSave/Source/PGXSaveRuntime/Public/PGXSaveSubsystem.h`).
- **Configuration & Settings:** `UPGXSaveConfig` (`Plugins/PGXSave/Source/PGXSaveRuntime/Public/PGXSaveConfig.h`), `UPGXSaveSettings` (`Plugins/PGXSave/Source/PGXSaveRuntime/Public/PGXSaveSettings.h`).
- **Core types & providers:** `UPGXSaveGame` (`Plugins/PGXSave/Source/PGXSaveRuntime/Public/PGXSaveGame.h`), `UPGXSaveSerializer` (`Plugins/PGXSave/Source/PGXSaveRuntime/Public/PGXSaveSerializer.h`), `FPGXSaveBackupManager` (`Plugins/PGXSave/Source/PGXSaveRuntime/Public/PGXSaveBackupManager.h`), `UPGXSaveProvider` / `UPGXSaveProvider_Default` (`Plugins/PGXSave/Source/PGXSaveRuntime/Public/PGXSaveProvider.h`).
- **Blueprint & Async:** `UPGXSaveBlueprintLibrary`, `UPGXAsyncAction_Save`, `UPGXAsyncAction_Load`, `UPGXAsyncAction_SaveToSlot`, `UPGXAsyncAction_LoadFromSlot`, and `K2Node_PGXGetSaveGameByDomain` (`PGXSaveNodes`).

## 4. Extension Contracts

- **Domain objects:** Subclass concrete `UPGXSaveGame` types per domain and register domains with `UPGXSaveConfig` (implement `UPGXSaveable` from `PGXCore` on participating systems/objects).
- **Custom storage:** Implement `UPGXSaveProvider` to swap storage backends without changing game callers.
- **Transactional safety:** Multi-domain load rolls back cleanly on failure; backup recovery verifies coherent body + checksum pairs.

## 5. Maturity & Known Limits

- **Maturity group:** Established preview systems (`20` public headers; actively exercised in `Samples/PGXDemo`).
- **Preview limits:** Project-specific save-data compatibility and migration policies remain the integrator's responsibility. Decompression enforces a bounded payload ceiling (64 MiB), concrete `UPGXSaveGame` checks, and `GVAS` header validation.

## 6. Minimal Usage Pattern

1. Add `PGXSaveRuntime` to `.Build.cs` and author a `UPGXSaveConfig` asset defining save directory, slot quota (`MaxSaveSlots`), and concrete `UPGXSaveGame` domain classes.
2. Resolve `UPGXSaveSubsystem` via `FPGXSubsystemResolver::GetGISubsystem<UPGXSaveSubsystem>(World)`.
3. Load existing state before mutating game counters, check write results, and leave unreadable player saves untouched rather than overwriting them (see `Samples/PGXDemo/README.md`).

## 7. Verification & Tests

- **Declared automation tests:** `11` tests under `PGX.Save`.
- **Command:** `Automation RunTests PGX.Save; Quit`.

## 8. Common AI Agent Pitfalls

- Writing automation tests against the player's real `DemoSlot` or shared save quota (`MaxSaveSlots = 1`)—always inject an isolated transient test `UPGXSaveConfig` directory and restore it on teardown.
- Advancing in-memory counters or state before confirming the save write succeeded (must roll back on failure).
- Linking `PGXSaveNodes` (`UncookedOnly`) into a runtime game module instead of `PGXSaveRuntime`.
- Passing abstract `UPGXSaveGame` classes or unvalidated slot names containing path traversal characters.
