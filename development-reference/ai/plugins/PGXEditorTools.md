# PGXEditorTools — AI Plugin Reference

## 1. Scope & Non-Goals

- **Implemented responsibility:** Editor-only aggregation hub bringing together the PGX Hub dashboard, quick-create helpers, config dashboard, Data Registry browser, system observer, asset auditor, and focused inspectors for selected runtime systems.
- **Non-goals:** Purely an `Editor` aggregation layer—must never be linked by runtime game modules or required for packaged Game/Shipping execution.

## 2. Modules & Dependencies

![PGXEditorTools: 1 declared module and 8 enabled plugin dependencies in its descriptor. This is not an execution order.](../../docs/diagrams/en/pgxeditortools.svg)

[Open the full diagram](../../docs/diagrams/en/pgxeditortools.svg) · [Editable Mermaid source](../../docs/diagrams/en/pgxeditortools.mmd)

Plugin guides: [English](../../docs/plugins/pgxeditortools/README.md) · [Español](../../docs/plugins/pgxeditortools/README.es.md).


- **Descriptor:** `Plugins/PGXEditorTools/PGXEditorTools.uplugin` (version `0.4.0`, maturity group: `Editor and verification tools`).
- **Runtime modules:** none.
- **Editor / tooling modules:** `PGXEditorToolsEditor` (`Editor`).
- **Plugin dependencies:** `PGXAudio`, `PGXCore`, `PGXGameFlow`, `PGXLoading`, `PGXMGOS`, `PGXPSO`, `PGXSave`, `PGXVersionControl`.
- **PGX module dependencies:** `PGXAudioRuntime`, `PGXCoreEditor`, `PGXCoreRuntime`, `PGXGameFlowRuntime`, `PGXLoadingRuntime`, `PGXMGOSRuntime`, `PGXPSORuntime`, `PGXSaveRuntime`, `PGXVersionControlEditor`.

## 3. Verified Entry Points

- **Hub & Dashboard:** `Plugins/PGXEditorTools/Source/PGXEditorToolsEditor/Public/Dashboard/FPGXHubTabSpawner.h`, `Plugins/PGXEditorTools/Source/PGXEditorToolsEditor/Public/Dashboard/SPGXPluginCard.h`, `Plugins/PGXEditorTools/Source/PGXEditorToolsEditor/Public/Dashboard/SPGXQuickCreate.h`.
- **Browsers & Observer:** `Plugins/PGXEditorTools/Source/PGXEditorToolsEditor/Public/Browser/FPGXConfigDashboardTabSpawner.h`, `Plugins/PGXEditorTools/Source/PGXEditorToolsEditor/Public/Browser/FPGXDataRegistryBrowserTabSpawner.h`, `Plugins/PGXEditorTools/Source/PGXEditorToolsEditor/Public/Observer/FPGXSystemObserverTabSpawner.h`, `Plugins/PGXEditorTools/Source/PGXEditorToolsEditor/Public/Observer/PGXObserverTypes.h`.
- **Inspectors & Auditor:** `Plugins/PGXEditorTools/Source/PGXEditorToolsEditor/Public/PGXAssetAuditor.h`, plus tab spawners for Event Debugger, GameFlow, LevelFlow, Loading, LogViewer, MessageInspector, and MGOS.

## 4. Extension Contracts

- **Tab registration:** Every inspector tab registers a unique Nomad tab ID and display name through `FGlobalTabmanager` with headless/Slate guards.
- **Read-only inspection:** Inspectors read runtime snapshots (including post-PIE retained snapshots) without mutating underlying runtime saves or configs during inspection.
- **Gameplay Tag prefixes:** `PGX.EventHandler`, `PGX.GameFlow`, `PGX.Loading`, `PGX.Message`, `PGX.Save`, `PGX.Test`.

## 5. Maturity & Known Limits

- **Maturity group:** Editor and verification tools (`28` public headers).
- **Preview limits:** Pulls in 8 PGX plugin dependencies (`PGXCore`, `PGXAudio`, `PGXGameFlow`, `PGXLoading`, `PGXMGOS`, `PGXPSO`, `PGXSave`, `PGXVersionControl`). If you only enable a tiny subset of PGX plugins in a project, disable `PGXEditorTools` unless all of its declared dependencies are enabled.

## 6. Minimal Usage Pattern

1. Enable `PGXEditorTools` alongside its 8 declared PGX plugin dependencies in an Unreal Editor project.
2. Open the PGX Hub from the Level Editor toolbar to inspect active configs, Data Registry entries, GameFlow states, and Save slots without modifying live data.
3. Keep all inspector tab logic strictly inside `Editor` modules and guard Slate calls against `-NullRHI`.

## 7. Verification & Tests

- **Declared automation tests:** `10` tests under `PGX.EditorTools`.
- **Command:** `Automation RunTests PGX.EditorTools; Quit`.

## 8. Common AI Agent Pitfalls

- Enabling `PGXEditorTools` in a subset project that omits one of its 8 required plugins (causes Unreal missing-plugin startup errors).
- Reusing a duplicate Slate tab ID across two inspector spawners.
- Performing mutating save or subsystem operations inside read-only inspector refresh ticks.
- Calling Slate tab spawners without checking `FSlateApplication::IsInitialized()` in `-NullRHI` / commandlet tests.
