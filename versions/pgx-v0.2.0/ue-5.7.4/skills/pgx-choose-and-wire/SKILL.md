---
name: pgx-choose-and-wire
description: Select the minimal set of PGX plugins for a gameplay or tooling requirement, verify maturity limits, and wire .uproject and .Build.cs dependencies cleanly.
---

# Workflow: Choose and Wire PGX Plugins

Use this workflow before copying PGX plugins into an Unreal Engine project or adding PGX module dependencies to `.uproject` or `.Build.cs`.

## 1. Define the Infrastructure Need

PGX provides infrastructure; your game owns the mechanics. Map your requirement to the smallest set of plugins using `ai/manifest.json` and `docs/plugins/catalog.md`:

- **Shared messaging, configuration, registry, logging, observability** -> `PGXCore` (required foundation).
- **State machines and session flow** -> `PGXGameFlow`.
- **Persistence, save slots, domains, migrations, backups** -> `PGXSave`.
- **Loading screens, level travel, streaming presentation** -> `PGXLoading`.
- **PSO warm-up and contextual activation** -> `PGXPSO`.
- **Audio playback, channels, music/dialogue, mixing** -> `PGXAudio`.
- **GC observation and memory incident telemetry** -> `PGXMGOS`.
- **Functional gameplay previews** -> `PGXAbility`, `PGXCrafting`, `PGXInput`, `PGXInteraction`, `PGXInventory`, `PGXSpawn`, `PGXTrade`.
- **Structured state previews (partial runtime scope)** -> `PGXAI`, `PGXCamera`, `PGXColony`, `PGXEnvironment`, `PGXUI`, `PGXVehicles`.
- **Editor and verification tools** -> `PGXDocs`, `PGXEditorTools`, `PGXScaffold`, `PGXSimHarness`, `PGXTutorials`, `PGXVersionControl`.

## 2. Check Real Maturity Boundaries Before Committing

Open `ai/plugins/<Plugin>.md` (Section 5: Maturity & Known Limits) and `KNOWN_ISSUES.md` for every candidate plugin:

- Do NOT pick `PGXAI` expecting a coding assistant (it is an in-game AI runtime preview).
- Do NOT pick `PGXCamera`, `PGXColony`, `PGXUI`, or `PGXVehicles` expecting complete visual presentation, UMG instantiation, or vehicle physics—they expose structured state services in this preview.
- Do NOT assume `PGXCrafting` or `PGXTrade` automatically mutate `PGXInventory` or currency balances; your project bridges those domains.
- Note that `PGXInput` currently keeps `UPGXInputSettings::ActiveConfig` as a reserved settings shape; see `Samples/PGXDemo/README.md` for how `UPGXInputBuffer` is wired in practice.

## 3. Compute the Exact Dependency Closure

1. Inspect `plugin_dependencies` and `pgx_module_dependencies` in `ai/manifest.json` and double-check each selected `Plugins/<Plugin>/<Plugin>.uplugin` and `.Build.cs`.
2. Always include `PGXCore` and every engine plugin declared in `.uplugin` (for example `EnhancedInput` for `PGXInput`, `GameplayAbilities` for `PGXAbility`, `AudioModulation` for `PGXAudio`, `CommonUI` where declared).
3. Copy plugin directories into your project's `Plugins/` folder without renaming them.
4. Enable only the plugins you need in `.uproject` (or keep the full 26-plugin constellation when matching the validated snapshot layout in `Samples/PGXDemo/PGXDemo.uproject`).
5. Add ONLY runtime module names (for example `PGXCoreRuntime`, `PGXGameFlowRuntime`, `PGXSaveRuntime`) to your game module's `PublicDependencyModuleNames` or `PrivateDependencyModuleNames` in `.Build.cs`. Never link `*Editor`, `UncookedOnly`, or `DeveloperTool` modules into a runtime game module.

## 4. Validate Wiring Early

1. Regenerate Unreal project files.
2. Build your Editor target first, then your Game target.
3. Verify there are no missing plugin warnings in the Unreal log and run the selected plugins' automation filters (see Section 7 of each `ai/plugins/<Plugin>.md`).
4. Remember: the published 26-plugin verification in `docs/validation/verification.md` does not automatically validate arbitrary subsets; test your exact subset in your target project.
