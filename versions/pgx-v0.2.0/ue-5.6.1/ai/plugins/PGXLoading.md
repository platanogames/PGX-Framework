# PGXLoading — AI Plugin Reference

## 1. Scope & Non-Goals

- **Implemented responsibility:** Loading presentation strategies, async asset loading, level flow coordination, streaming progress tracking, and loading profiles.
- **Non-goals:** Does not own gameplay state-machine authority (`PGXGameFlow`) or PSO compilation (`PGXPSO`), and does not guarantee packaged-build validation across all target platforms yet.

## 2. Modules & Dependencies

![PGXLoading: 2 declared modules and 1 enabled plugin dependency in its descriptor. This is not an execution order.](../../docs/diagrams/en/pgxloading.svg)

[Open the full diagram](../../docs/diagrams/en/pgxloading.svg) · [Editable Mermaid source](../../docs/diagrams/en/pgxloading.mmd)

Plugin guides: [English](../../docs/plugins/pgxloading/README.md) · [Español](../../docs/plugins/pgxloading/README.es.md).


- **Descriptor:** `Plugins/PGXLoading/PGXLoading.uplugin` (version `1.0.0`, maturity group: `Established preview systems`).
- **Runtime modules:** `PGXLoadingRuntime`.
- **Editor / tooling modules:** `PGXLoadingEditor` (`Editor`).
- **Plugin dependencies:** `PGXCore`.
- **PGX module dependencies:** `PGXCoreRuntime` (runtime), `PGXCoreEditor` (editor).

## 3. Verified Entry Points

- **Subsystems:** `UPGXLoadingSubsystem` (`Plugins/PGXLoading/Source/PGXLoadingRuntime/Public/PGXLoadingSubsystem.h`), `UPGXLevelFlowSubsystem` (`Plugins/PGXLoading/Source/PGXLoadingRuntime/Public/PGXLevelFlowSubsystem.h`).
- **Configuration & Settings:** `UPGXLoadingConfig`, `UPGXLoadingProfile`, `UPGXLevelFlowConfig`, `UPGXLevelProfile`, `UPGXLoadingSettings`, `UPGXLevelFlowSettings`.
- **Runtime helpers & Blueprint:** `UPGXAsyncLoader` (`Plugins/PGXLoading/Source/PGXLoadingRuntime/Public/PGXAsyncLoader.h`), `UPGXLoadingBlueprintLibrary`, `UPGXLevelFlowBlueprintLibrary`, `FPGXLoadingResult`, `FPGXLevelFlowResult`.
- **Editor Inspector:** `SPGXLoadingPanel` (`Plugins/PGXLoading/Source/PGXLoadingEditor/Public/Panel/SPGXLoadingPanel.h`).

## 4. Extension Contracts

- **Profiles & visual strategies:** Configure loading screens and streaming phases through `UPGXLoadingProfile` / `UPGXLevelProfile`.
- **Message-driven bridge:** Coordinates with `PGXPSO` and `PGXGameFlow` via `PGXCore` typed messages (temporary flow transitions, PSO progress updates, and travel/network failure recovery).
- **Gameplay Tag prefixes:** `PGX.LevelFlow`, `PGX.Loading`, `PGX.PSO`.

## 5. Maturity & Known Limits

- **Maturity group:** Established preview systems (`33` public headers).
- **Preview limits:** Packaged-target loading coverage remains open; verify movie-player/widget behavior in packaged builds for your target platform.

## 6. Minimal Usage Pattern

1. Add `PGXLoadingRuntime` to `.Build.cs` and author `UPGXLoadingConfig` / `UPGXLoadingProfile` (and `UPGXLevelFlowConfig` for multi-level flows).
2. Resolve `UPGXLoadingSubsystem` or `UPGXLevelFlowSubsystem` through `FPGXSubsystemResolver`.
3. Initiate transitions via the subsystem API and handle failure/completion delegates cleanly.

## 7. Verification & Tests

- **Declared automation tests:** `23` tests under `PGX.Loading`.
- **Command:** `Automation RunTests PGX.Loading; Quit`.

## 8. Common AI Agent Pitfalls

- Binding global `FCoreUObjectDelegates` map-load callbacks without filtering by the owning `UWorld` / `UGameInstance` (causes Multi-PIE cross-talk).
- Ignoring travel or network failure recovery paths, leaving a loading overlay stuck open.
- Relying on direct module dependencies on `PGXGameFlowRuntime` or `PGXPSORuntime` instead of `PGXCore` bridge messages.
- Assuming Editor PIE loading tests prove packaged-build MoviePlayer or async-streaming behavior.
