---
name: pgx-ue-migration
description: Evaluate, compile, and verify a PGX snapshot on a new Unreal Engine 5.x version using disciplined target rules, asset provenance checks, and honest evidence boundaries.
---

# Workflow: Evaluate or Migrate PGX Across Unreal Engine 5.x Versions

Use this workflow when testing an existing PGX snapshot on a different Unreal Engine 5.x minor/patch version (for example moving between UE 5.6.x, 5.7.x, and 5.8.x).

## 1. Never Mutate Your Canonical Copy in Place

1. Create an isolated working copy or branch before switching engine associations or regenerating binaries.
2. Read `docs/validation/verification.md`, `KNOWN_ISSUES.md`, and `CHANGELOG.md` to confirm which Unreal Engine version the current snapshot was originally validated against.
3. Never assume that a result on one UE minor version (or on `PGXCore` alone) transfers to all 26 plugins on another UE version.

## 2. Check Target Rules and Engine API Differences

1. Inspect `*.Target.cs` files (see `Samples/PGXDemo/Source/PGXDemo.Target.cs` and `PGXDemoEditor.Target.cs`): avoid pinning `DefaultBuildSettings` or `IncludeOrderVersion` to an enum value that does not exist on older UE branches unless version-guarded.
2. Check engine-version-sensitive subsystems identified across PGX plugins:
   - `PGXPSO`: skeletal vertex factory / shader pipeline types can change across UE 5.6–5.8 (`#if ENGINE_MAJOR_VERSION` / `ENGINE_MINOR_VERSION` guards).
   - `PGXAudio`: check both legacy and Audio Modulation backend paths when engine audio APIs evolve.
   - `PGXEditorTools`, `PGXDocs`, `PGXTutorials`, `PGXVersionControl`: inspect Slate, `ISourceControlProvider`, and `AssetTools` deprecations/warnings.
   - `PGXInput`, `PGXAbility`, `PGXUI`: inspect Enhanced Input, GAS, and CommonUI/UMG header includes and deprecation macros.
3. Prefer fixing deprecation warnings and compile errors cleanly over silencing engine warnings.

## 3. Binary Assets and Content Compatibility

- Unreal `.uasset` and `.umap` packages saved by a **newer** engine version cannot be loaded by an **older** engine version.
- For `Samples/PGXDemo`, never hand-edit or copy binary packages from another project. Re-author with the lowest target engine using `PGXDemoAuthor` (`-create` + `-verify` with receipt) as documented in `Samples/PGXDemo/README.md`.

## 4. Full Verification Matrix (Per Engine Version)

For every Unreal Engine version you want to claim support for, execute and record separately:

1. Clean Editor target build (`Win64 Development`).
2. Clean Game target build (`Win64 Development`, plus `Shipping` if required by your project).
3. Headless Editor Automation tests across enabled `PGX.*` prefixes (confirming zero leaked worlds and zero skipped failures).
4. `PGX.Demo` single-launch and two-launch persistence checks (`-PGXDemoProofWrite` followed by `-PGXDemoProofRead`).
5. Packaged runtime smoke check (and manual interactive UI/input check if claiming playable packaged support—headless startup alone does not verify interactive controls).
