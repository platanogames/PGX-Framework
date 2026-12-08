# Changelog

Public release changes for PGX Framework are recorded here.

PGX follows [Keep a Changelog](https://keepachangelog.com/en/1.1.0/) and uses
Semantic Versioning for tagged public snapshots. During the `0.x` Development
Preview, incompatible API changes may occur between releases and will be called
out explicitly.

## [Unreleased]

Changes after the 0.2.0 cut will be recorded here.

## [0.2.0] — Development Preview

> PGX v0.2.0 source cut. Check the release catalog for actual published downloads. The underlying runtime passed Windows Editor and Shipping builds and 421/421 public automation tests per engine on UE 5.6.1, 5.7.4 and 5.8.4. Packaged smoke checks were headless: visible rendering, human input and other platforms were not verified. Published v0.1.1 assets remain unchanged.

### Added

- Each of the 26 public plugins now has English and Spanish guides with an embedded module map, a text alternative and its editable Mermaid source. The Save, GameFlow and sample interaction guides also show execution paths. GameFlow documentation now distinguishes a missing source-state rule from acceptance of the overall transition.

- Added the self-contained **PGX AI-Ready Pack** for external AI coding assistants: canonical `AGENTS.md` (with optional root forwarding adapters), generated `llms.txt` and `ai/manifest.json` (covering all 26 public plugins and 48 Unreal modules directly from source), 26 uniform 8-section plugin reference sheets under `ai/plugins/`, 6 portable `SKILL.md` workflows under `skills/`, EN/ES README guidance, and deterministic zero-drift validation integrated into the public release export.
- Expanded C++ automation regression coverage across runtime and editor plugins, covering subsystem lifecycles, serialization integrity, pool reuse, input buffering, UI layer management, and editor path containment.
- Added `UPGXCraftingBlueprintLibrary` and `UPGXAbilityTestUtility::RunAllTests` to align Blueprint and verification-dashboard integration.

### Changed

- Updated `NOTICE` with explicit third-party attributions for MD4C (MIT) and Unreal Engine (EULA), and removed embedded third-party reference files and orphan icon assets from `PGXCore`.
- Normalized SPDX Apache-2.0 headers and module/plugin dependency declarations across runtime and editor plugins.
- Hardened `FPGXSubsystemResolver` with polymorphic subclass resolution for the Class Override Pattern and unified observability JSON envelope validation and sensitive-field redaction.
- Excluded non-Shipping console commands and test utilities cleanly from Shipping targets.

### Fixed

- The official export checks that the AI catalog and references match the source files and paths actually shipped. It stops before creating a snapshot if the documentation is stale.

- **Sample saves & automation isolation:** PIE automation tests in `PGXDemo` now inject an isolated transient save configuration under `SaveGames/PGXDemo/Automation` (restored on `EndPlay`), preventing `SlotFull` failures when a real player `DemoSlot` already exists under `MaxSaveSlots = 1`. Failed `SaveContext` writes in `APGXDemoGameMode` now revert both `InteractionCount` and the `GameFlow` transition.
- **Public third-party notice:** synchronized the MD4C local control-flow portability modification note into `distribution/public/NOTICE` so the distributed public `NOTICE` matches root `NOTICE`.
- **Editor automation:** extended `FScopedStandaloneWorldCleanup` to the remaining three standalone test fixtures in `PGXAbilityTestUtility`, `PGXMessageAutomationTests`, and `PGXCoreStabilizationTests`, with explicit world-context release assertions.

- **Interaction:** spatial regression tests now exercise PGX's actual candidate filter directly for non-finite coordinates, rather than assigning an invalid transform to an Unreal actor. Finite, large-world-coordinate targets still go through normal registration, querying and ranking.

- **Docs:** the public export explicitly includes the viewer's welcome chapter and manifest, not the entire plugin Docs directory. The documentation manifest exports identically with LF or CRLF; other arbitrary resource JSON remains byte-preserved. Its discovery test checks the actual chapter. An unreachable fallback in the vendored Markdown parser was moved into the default branch without disabling compiler warnings.
- **SimHarness:** the GameFlow integration scenario now uses its own four-state rule set and checks that a destination outside its configured allowlist is rejected. It no longer relies on project-wide game rules.

- **Editor automation:** standalone test fixtures now release the worlds they create. Previously, tests could pass individually but the editor could abort when a later test opened the demo map. This change is scoped to test-owned worlds, not player worlds or save files.

- **Sample content:** the demo map and its six configuration assets were re-authored with Unreal Engine 5.6.1. The generator now records the actual engine and compares the verification receipt with the actual package and source hashes; an altered receipt is rejected.
- The public export identifies its own framework version instead of reusing the v0.1.1 release ID. The published v0.1.1 snapshot is unchanged.

- **Sample build:** the Game and Editor targets use the installed Unreal branch's build and include-order settings instead of requesting UE 5.7-only options.
- **Sample saves:** the automation test uses a dedicated slot, not the player's save. An unreadable existing save is left alone and the counter is only advanced after a successful write. The demo test can verify the count across two editor launches.

- Fixed public sample export from clean Git checkouts on Windows and other platforms. The pinned sample text now uses LF consistently; binary assets are still checked byte for byte.

- **Core**: Fixed Multi-PIE console command unregistration use-after-free in `FPGXConsoleCommandRegistry`, added GC reference tracking in `UPGXDataRegistrySubsystem`, bounded re-entrant message broadcast cycles in `UPGXMessageSubsystem`, guarded singleton cache constraints in `UPGXEventHandlerSubsystem`, and hardened `UPGXLogSubsystem` weak-pointer async dispatch and fallback rendering.
- **GameFlow & Save**: Unified state authority and transition payloads in `PGXGameFlow`; fixed `UPGXSaveSerializer` `GVAS` header validation, bounded decompression (64 MiB limit), strict concrete `UPGXSaveGame` class checks, transactional multi-domain load rollback, coherent body+checksum backup recovery across sync/async paths, and atomic slot copy/delete propagation.
- **Loading, PSO, Audio & MGOS**: Isolated `PGXLoading` map callbacks per owning world/GameInstance, fixed `PGXLoading`–`PGXPSO`–`PGXGameFlow` bridge ordering and travel failure recovery, added UE 5.6 skeletal vertex factory fallback and Multi-PIE pause refcounting in `PGXPSO`, and hardened `PGXAudio` and `PGXMGOS` lifecycle and Shipping boundaries.
- **Gameplay Systems (Inventory, Interaction, Spawn, Trade, Crafting, Input, UI, Ability, Environment)**: Fixed atomic inventory exchanges and non-mutating queries; fixed strict IEEE-754 finite checks in `PGXInteraction` and `PGXInputBuffer`; hardened `PGXSpawn` poolable reuse and self-destroying `BeginPlay()` actor rejection; fixed `PGXAbilityComponent` lifecycle teardown; and hardened `PGXTrade`, `PGXCrafting`, `PGXUI`, and `PGXEnvironment` initialization, focus, and cleanup invariants.
- **Editor Tooling (EditorTools, SimHarness, Scaffold, Tutorials, Docs, VersionControl)**: Eliminated tab ID collisions and unintended read-path mutations in `PGXEditorTools`; hardened `PGXSimHarness` coverage reporting, NullRHI/headless guards, and `/Game` path containment; fixed `PGXScaffold` single-pass variable resolution and rollback; constrained `PGXTutorials` cleanup to tracked tutorial assets and headless-safe UI checks; hardened `PGXDocs` path/image validation and search fallback; and fixed `PGXVersionControl` store atomic persistence, strict JSON boolean validation, and header validator scope parsing.
- **Postponed Preview Plugins**: Applied build hygiene, header normalization, and defensive teardown/headless guards without activating deferred preview features.

## [0.1.1] - 2026-08-10

### Added

- A versioned public catalog under `versions/vX.Y.Z/` on the single `release`
  branch.
- `Samples/PGXDemo`, a ready-to-open Unreal Engine 5.7.4 project that
  demonstrates Message, GameFlow, Save and InputBuffer.
- Editor and Game verification for the complete 26-plugin constellation.

### Changed

- Updated the supported evaluation boundary to Unreal Engine 5.7.4 on Windows
  Development targets.
- Moved version-specific plugins, documentation and samples beneath their
  immutable version root.
- Clarified that GitHub automatic source archives contain the cumulative
  catalog; the version-specific release artifact is the preferred download.

### Fixed

- Corrected command ownership, editor registration order, sample startup and
  public-layout test discovery.
- Corrected Ability asset tags, GameFlow sorting, Input configuration,
  Loading transitions and Spawn console dispatch.

## [0.1.0] - 2026-08-09

### Added

- Bilingual Development Preview documentation.
- Public monorepo structure for the expanded 26-plugin, 48-module preview.
- Functional and structured preview systems for ability, AI, camera, colony,
  crafting, environment, input, interaction, inventory, spawning, trade, UI and vehicles.
- PGXSimHarness as an editor verification and demonstration tool.
- Release-boundary documentation, known-issues tracking, roadmap, and third-party notices.
- Architecture maps, dependency reference, runtime flows, plugin catalog and
  verification boundary.

### Changed

- The public distribution model now uses reviewed, immutable release snapshots
  produced from the canonical development monorepo.
- Historical `stub` labels now distinguish functional previews, structured
  previews, concept shells and true stubs.

### Security

- Public release preparation now requires path, provenance, dependency, license,
  secret, and clean-clone validation before a tag can be created.

## Release status

The v0.2.0 Development Preview identifies this source cut. Use the catalog and its GitHub Release for verified publication state and exact engine assets. v0.1.0 and v0.1.1 remain immutable historical releases.
