---
name: pgx-new-plugin
description: Scaffold and structure a new PGX-compatible Unreal Engine plugin with clean Runtime/Editor module separation, inward Core dependencies, observability, and automation tests.
---

# Workflow: Create a New PGX-Compatible Plugin or Module

Use this workflow when adding a new modular plugin or extending PGX with a new runtime/editor module pair.

## 1. Check Existing Coverage First

1. Inspect `ai/manifest.json` and `docs/plugins/catalog.md` to confirm the capability does not already exist in an existing plugin.
2. Read `ai/plugins/PGXCore.md`, `ai/plugins/PGXScaffold.md`, and `docs/architecture/overview.md` to follow established module layouts and base classes.

## 2. Enforce PGX Plugin Topology

Structure the plugin under `Plugins/<PluginName>/`:

- `<PluginName>.uplugin`: declare exact `Modules` (`Runtime` separate from `Editor` / `UncookedOnly` / `DeveloperTool`), explicit `LoadingPhase`, and minimal `Plugins` dependencies (`PGXCore` plus required Unreal Engine plugins only).
- `Source/<PluginName>Runtime/<PluginName>Runtime.Build.cs`: depend inward on `PGXCoreRuntime` and required Unreal runtime modules. Never depend on sibling feature runtime modules or any `*Editor` module.
- `Source/<PluginName>Editor/<PluginName>Editor.Build.cs` (optional): host Slate inspectors, asset factories, custom detail layouts, and editor commands here only; depend on `<PluginName>Runtime`, `PGXCoreRuntime`, and `PGXCoreEditor`.

## 3. Implement Core Contracts Consistently

- **Subsystems:** derive from `UPGXGameInstanceSubsystem`, `UPGXWorldSubsystem`, or `UPGXEngineSubsystem` so the Class Override Pattern and lifecycle hooks work uniformly.
- **Configuration:** derive configuration assets from `UPGXConfigDataAsset` (or `UPGXDataAsset`) and keep project-wide defaults in a `UDeveloperSettings` subclass where appropriate.
- **Messaging & Tags:** define plugin Gameplay Tags under a clear `PGX.<System>.*` (or `<Project>.<System>.*`) hierarchy and coordinate across systems via `UPGXMessageSubsystem`.
- **Observability & Logging:** log via `PGXCore` logging/trace primitives, validate `ToJson()` / `FromJson()` envelopes strictly, and redact sensitive fields.
- **Shipping & Headless Safety:** wrap development console commands in `#if !UE_BUILD_SHIPPING`, wrap automation tests in `#if WITH_DEV_AUTOMATION_TESTS`, and guard Slate/UI code against `-NullRHI` and commandlets (`FSlateApplication::IsInitialized()`).
- **Licensing & Hygiene:** include clean SPDX license headers, avoid absolute workstation paths, and keep generated/binary artifacts out of source trees.

## 4. Add Verification and Documentation

1. Add C++ automation tests under `Source/<PluginName>/Private/Tests/` (and editor tests under `<PluginName>Editor`) following `skills/pgx-automation-tests/SKILL.md`.
2. Build clean Editor and Game targets (and check Shipping compilation if your project ships).
3. If contributing to the PGX monorepo itself, register/update the plugin sheet under `ai/plugins/<PluginName>.md` and run the pack generator and validator in the same version.
