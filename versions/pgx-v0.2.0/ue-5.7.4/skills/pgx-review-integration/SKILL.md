---
name: pgx-review-integration
description: Audit a PGX plugin change or project integration for dependency leaks, lifecycle/GC bugs, Shipping guards, save isolation, preview overclaims, and test hygiene.
---

# Workflow: Review a PGX Integration or Plugin Change

Use this workflow when performing a pre-merge or independent review of C++ code, `.uplugin`/`.Build.cs` changes, Blueprint/DataAsset wiring, or documentation touching PGX.

## 1. Architecture & Dependency Boundary Check

1. Compare modified `.uplugin` and `.Build.cs` files against `ai/manifest.json` and `docs/architecture/modules-and-dependencies.md`.
2. Fail review if a feature runtime module adds a direct dependency on a sibling feature runtime module (must coordinate through `PGXCore` messages, registry, or shared core interfaces).
3. Fail review if any runtime module depends on an `Editor`, `UncookedOnly`, or `DeveloperTool` module, or includes `UnrealEd` / editor headers without `#if WITH_EDITOR`.

## 2. Lifecycle, Multi-PIE, GC, and Thread Safety Check

Inspect every touched subsystem, component, and delegate binding:

- **Class Override compatibility:** does resolution work when a game subclasses a PGX subsystem (`FPGXSubsystemResolver` / polymorphic lookup)?
- **Multi-PIE & teardown isolation:** are static caches, global map-load delegates, console commands (`FPGXConsoleCommandRegistry`), and world references scoped per owning `UGameInstance` / `UWorld` and cleaned up on `Deinitialize` / `EndPlay`?
- **GC safety:** are `UObject*` pointers stored in `UPROPERTY()`, `TObjectPtr<>`, `TStrongObjectPtr<>`, `TWeakObjectPtr<>`, or `AddReferencedObjects()`—never raw non-GC pointers?
- **Async callbacks:** do background/async lambdas capture weak pointers (`TWeakObjectPtr`) and marshal UObject access back to the game thread?
- **IEEE-754 numeric guards:** do distances, weights, timestamps, ranges, and durations validate `FMath::IsFinite(...)` and bounds?

## 3. Persistence, Serialization, and Security Check

- Do save operations validate magic headers, bounded decompression limits, concrete `UPGXSaveGame` subclasses, and slot names (no path traversal)?
- Are multi-domain save/load operations transactional with clean rollback on failure?
- Do tests strictly isolate their save slot/directory from real player saves?
- Do file/doc/changelist tools enforce path containment and reject `..` traversal?
- Do observability/logging outputs redact sensitive fields cleanly?

## 4. Build Targets, Headless Safety, and Documentation Honesty

- Are debug console commands and test utilities guarded with `#if !UE_BUILD_SHIPPING` and `#if WITH_DEV_AUTOMATION_TESTS`?
- Are Slate/Editor UI paths guarded for `-NullRHI` and commandlets?
- Do standalone tests clean up created `UWorld` instances (`FScopedStandaloneWorldCleanup`)?
- Do docs, READMEs, and changelogs accurately reflect what was actually compiled and executed (engine version, target, Editor vs Game vs packaged), without claiming unimplemented preview features as complete?
