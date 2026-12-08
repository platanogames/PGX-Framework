---
name: pgx-feature-end-to-end
description: Design and implement a gameplay feature on top of PGX subsystems using typed Gameplay Tag messages, Data Assets, Class Override Pattern, and isolated tests.
---

# Workflow: Implement a Gameplay Feature End-to-End

Use this workflow when building game mechanics on top of one or more PGX runtime plugins (for example combining `PGXCore`, `PGXGameFlow`, `PGXSave`, and `PGXInput`, as in `Samples/PGXDemo`).

## 1. Ground Yourself in the Target Plugins

1. Read `ai/manifest.json` and open ONLY the `ai/plugins/<Plugin>.md` sheets for the systems involved.
2. Read `docs/architecture/runtime-flows.md` and `Samples/PGXDemo/README.md` to match the idiomatic cross-plugin pattern.
3. Open the exact public headers referenced in Section 3 ("Verified Entry Points") of each sheet before writing any C++ `#include` or symbol name.

## 2. Keep Plugin Boundaries Clean

- **Game owns mechanics; PGX owns infrastructure.** Put game-specific actors, widgets, rules, and content inside your game module, not inside `Plugins/PGX*`.
- **Coordinate via `PGXCore` Messages, not cross-feature coupling.** Publish typed payloads through `UPGXMessageSubsystem` on explicit `FGameplayTag` channels rather than coupling unrelated feature systems directly.
- **Declare Gameplay Tags in config.** Register your project tags in `Config/DefaultGameplayTags.ini` (or via `UE_DEFINE_GAMEPLAY_TAG` in C++) and verify every tag exists before requesting it at runtime.
- **Author data in Data Assets or DataTables.** Configure transitions, save slots/domains, recipes, or audio profiles in `UPGXConfigDataAsset` / `UPGXDataAsset` / `UPGXDataTableAsset` assets rather than hardcoding magic literals.

## 3. Extend Subsystems with the Class Override Pattern

When your game needs custom logic inside a PGX subsystem:

1. Subclass the PGX base subsystem (`UPGXGameInstanceSubsystem`, `UPGXWorldSubsystem`, or `UPGXEngineSubsystem` derivatives) as a concrete non-abstract C++ class in your game module.
2. PGX base subsystems override `ShouldCreateSubsystem()` and yield automatically when a concrete subclass exists—no manual disable toggle is needed.
3. Resolve overridden subsystems with `FPGXSubsystemResolver` (or subclass-aware queries) so callers receive your active subclass instead of failing on a missing base instance.

## 4. Handle State, Persistence, and Failure Atomically

- When combining state transitions (`PGXGameFlow`) and persistence (`PGXSave`), guard against partial failure: if a save write fails, revert local counters and state transitions cleanly (see `Samples/PGXDemo` for the rollback pattern).
- Never mutate or overwrite an unreadable existing player save silently; preserve unreadable files and surface a clear failure path.
- Unregister message listeners, delegates, and timers cleanly in `EndPlay` / `Deinitialize`.

## 5. Verify Before Closing

1. Build both the Editor target and Game target cleanly (check Shipping guards for any non-Shipping debug commands).
2. Add or run targeted automation tests (`skills/pgx-automation-tests/SKILL.md`) using isolated worlds and dedicated test save slots.
3. Confirm in PIE (and across two launches when persistence is involved) that reload reads persisted state before mutating it.
