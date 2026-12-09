# PGX Framework — AI Assistant Instructions

**PGX provides the infrastructure. You make the gameplay.**

PGX Framework is a modular Unreal Engine 5 C++ and Blueprint plugin constellation (**26 public plugins, 48 Unreal modules** in this snapshot) for shared configuration, typed messaging, state flow, persistence, audio, loading, and editor diagnostics.

> **Development Preview notice:** PGX is in `0.x` Development Preview. Check `README.md`, `docs/plugins/catalog.md`, `docs/validation/verification.md`, and `KNOWN_ISSUES.md` before assuming API stability, packaged/Shipping behavior, or engine-version support.

## 1. Progressive Loading Protocol (Do Not Scan Everything)

Never load all 26 plugins or all public headers into context at once. Follow this four-step order:

1. **Locate scope** in `ai/manifest.json` (machine-readable inventory of all 26 plugins, 48 modules, dependencies, public entry points, tag prefixes, and automation test prefixes) or `llms.txt` (concise human/LLM index).
2. **Read only the relevant plugin sheet(s)** under `ai/plugins/<Plugin>.md` (8 uniform sections per plugin: Scope, Modules & Dependencies, Verified Entry Points, Extension Contracts, Maturity & Limits, Minimal Usage Pattern, Verification & Tests, Common AI Agent Pitfalls).
3. **Follow the matching portable workflow skill** under `skills/<workflow>/SKILL.md` before designing, coding, testing, or reviewing.
4. **Verify against source before editing**: open the plugin's `.uplugin`, `.Build.cs`, and the specific `.h`/`.cpp` files referenced by the sheet. Never invent headers, class names, `UFUNCTION` signatures, or Gameplay Tags from memory.

## 2. Task-to-File Routing Table

| Task | Read First | Follow Workflow Skill |
|---|---|---|
| Choose which PGX plugins fit a feature and wire `.uplugin` / `.Build.cs` | `ai/manifest.json`, `docs/plugins/catalog.md`, `docs/architecture/modules-and-dependencies.md` | `skills/pgx-choose-and-wire/SKILL.md` |
| Implement a gameplay feature using PGX (Core Messages + GameFlow + Save + Input, etc.) | Relevant `ai/plugins/<Plugin>.md`, `Samples/PGXDemo/README.md`, `docs/architecture/runtime-flows.md` | `skills/pgx-feature-end-to-end/SKILL.md` |
| Add a new plugin or runtime/editor module following PGX conventions | `ai/plugins/PGXCore.md`, `ai/plugins/PGXScaffold.md`, `docs/architecture/overview.md` | `skills/pgx-new-plugin/SKILL.md` |
| Write or run Unreal C++ automation tests safely | Target `ai/plugins/<Plugin>.md` (Section 7), `docs/validation/verification.md` | `skills/pgx-automation-tests/SKILL.md` |
| Review an integration for architecture, lifecycle, Shipping, and hygiene issues | `docs/architecture/system-map.md`, `KNOWN_ISSUES.md`, relevant `ai/plugins/<Plugin>.md` | `skills/pgx-review-integration/SKILL.md` |
| Evaluate or port a project across Unreal Engine 5.x versions | `docs/validation/verification.md`, `Samples/PGXDemo/README.md`, `CHANGELOG.md` | `skills/pgx-ue-migration/SKILL.md` |

## 3. Non-Negotiable PGX Architectural Invariants

1. **Inward dependencies only:** feature runtime modules depend inward on `PGXCore` and Unreal Engine modules, never directly on sibling feature runtime modules. Coordinate across plugins through `PGXCore` typed Gameplay Tag messages (`UPGXMessageSubsystem`), `UPGXDataRegistrySubsystem`, or shared core interfaces.
2. **Strict Runtime vs Editor split:** `Editor`, `UncookedOnly`, and `DeveloperTool` modules never leak into runtime targets. Guard development-only console commands and test utilities behind `#if !UE_BUILD_SHIPPING` and `#if WITH_DEV_AUTOMATION_TESTS`.
3. **Class Override Pattern:** `UPGXGameInstanceSubsystem`, `UPGXWorldSubsystem`, and `UPGXEngineSubsystem` override `ShouldCreateSubsystem()` so the PGX base yields automatically when your game defines a concrete subclass. Resolve subsystems via `FPGXSubsystemResolver` (or subclass-safe queries) when overriding base subsystems.
4. **Data-Driven configuration:** author configuration in `UPGXConfigDataAsset` / `UPGXDataAsset`, DataTables (`UPGXDataTableAsset` / `UPGXRegistryDefinition`), and `FGameplayTag` hierarchies rather than hardcoded `/Game/...` paths or raw string keys.
5. **Respect real maturity boundaries:** presence in `Plugins/` does not mean every planned capability is implemented. `PGXAI` is an in-game AI runtime preview (not an AI coding assistant); `PGXCamera`, `PGXColony`, `PGXUI`, and `PGXVehicles` are structured state previews without full runtime presentation/physics; `PGXCrafting` and `PGXTrade` do not mutate external inventories or currencies automatically. Always read Section 5 ("Maturity & Known Limits") of the plugin sheet first.
6. **Isolated tests and clean teardown:** standalone automation tests must release any world they create (see `FScopedStandaloneWorldCleanup` in `PGXCore`), and save tests must target an isolated test save directory/slot—never the player's save slot.
7. **Honest verification claims:** compile and execute automation tests for every code change. Never generalize an Editor or single-engine result to Shipping, Packaged targets, other platforms, or untested Unreal Engine versions.

## 4. Reference Sample (`Samples/PGXDemo`)

`Samples/PGXDemo/PGXDemo.uproject` is the verified minimal integration showing four systems end-to-end:

- `PGXCore` Messages (`PGX.Demo.Event.Interacted`)
- `PGXGameFlow` (`Ready` / `Interacted` transitions)
- `PGXSave` (`DemoSlot` persistence with rollback on write failure)
- `PGXInput` (`UPGXInputBuffer` tagged record-and-consume)

The other 22 plugins are enabled in `PGXDemo` for dependency, load, and link validation only—do not assume the sample exercises their runtime behavior.

## 5. Build and Verification Commands (Windows Reference)

Replace `<UE_ROOT>` with your local Unreal Engine installation path and `<PROJECT>` with the path to your `.uproject` (for example `Samples/PGXDemo/PGXDemo.uproject`):

```powershell
# 1. Build Editor target
& "<UE_ROOT>\Engine\Build\BatchFiles\Build.bat" PGXDemoEditor Win64 Development "<PROJECT>" -WaitMutex -NoHotReload

# 2. Build Game target
& "<UE_ROOT>\Engine\Build\BatchFiles\Build.bat" PGXDemo Win64 Development "<PROJECT>" -WaitMutex -NoHotReload

# 3. Run a targeted plugin automation suite headless (replace PGX.Core with the plugin's test prefix)
& "<UE_ROOT>\Engine\Binaries\Win64\UnrealEditor-Cmd.exe" "<PROJECT>" `
  -ExecCmds="Automation RunTests PGX.Core; Quit" `
  -unattended -nop4 -NullRHI -nosplash -stdout -FullStdOutLogOutput

# 4. Run the PGXDemo round-trip check
& "<UE_ROOT>\Engine\Binaries\Win64\UnrealEditor-Cmd.exe" "<PROJECT>" `
  -ExecCmds="Automation RunTests PGX.Demo; Quit" `
  -unattended -nop4 -NullRHI -nosplash -stdout -FullStdOutLogOutput
```

Always check Section 7 of `ai/plugins/<Plugin>.md` for the exact `PGX.<Area>` test prefix before running tests.

## 6. Key Public Entry Points

- `AGENTS.md`: this canonical guide (optional root adapter files forward here automatically).
- `llms.txt`: compact top-level documentation and plugin index.
- `ai/manifest.json`: structured JSON inventory generated directly from the public plugin source tree.
- `ai/plugins/<Plugin>.md`: 26 uniform plugin reference sheets.
- `skills/<workflow>/SKILL.md`: 6 portable task workflows.
- `docs/plugins/catalog.md`, `docs/architecture/modules-and-dependencies.md`, `docs/validation/verification.md`, `KNOWN_ISSUES.md`: human architecture and verification docs.
