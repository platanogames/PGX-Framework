# PGXEnvironment — AI Plugin Reference

## 1. Scope & Non-Goals

- **Implemented responsibility:** Environmental zones, authored variable definitions, tick profiles, deterministic seeds, severity thresholds, and environment modifiers managed through a world/game subsystem.
- **Non-goals:** Does **not** drive rendering/weather shaders, SkyAtmosphere/VolumetricCloud visuals, or full editor visualization tooling in this preview.

## 2. Modules & Dependencies

![PGXEnvironment: 1 declared module and 1 enabled plugin dependency in its descriptor. This is not an execution order.](../../docs/diagrams/en/pgxenvironment.svg)

[Open the full diagram](../../docs/diagrams/en/pgxenvironment.svg) · [Editable Mermaid source](../../docs/diagrams/en/pgxenvironment.mmd)

Plugin guides: [English](../../docs/plugins/pgxenvironment/README.md) · [Español](../../docs/plugins/pgxenvironment/README.es.md).


- **Descriptor:** `Plugins/PGXEnvironment/PGXEnvironment.uplugin` (version `0.0.1`, maturity group: `Structured previews`).
- **Runtime modules:** `PGXEnvironmentRuntime`.
- **Editor / tooling modules:** none.
- **Plugin dependencies:** `PGXCore`.
- **PGX module dependencies:** `PGXCoreRuntime`.

## 3. Verified Entry Points

- **Subsystem:** `UPGXEnvironmentSubsystem` (`Plugins/PGXEnvironment/Source/PGXEnvironmentRuntime/Public/PGXEnvironmentSubsystem.h`).
- **Data Assets & Settings:** `UPGXEnvironmentConfig`, `UPGXEnvironmentVariable`, `UPGXEnvironmentZoneDefinition`, `UPGXEnvironmentTickProfile`, `UPGXEnvironmentSettings`.
- **Blueprint & Types:** `UPGXEnvironmentBlueprintLibrary`, `UPGXEnvironmentTestUtility`, `FPGXEnvironmentResult` (`Plugins/PGXEnvironment/Source/PGXEnvironmentRuntime/Public/PGXEnvironmentTypes.h`).

## 4. Extension Contracts

- **Data-driven environment variables & zones:** Define bounded scalar/state variables in `UPGXEnvironmentVariable`, spatial/logical zones in `UPGXEnvironmentZoneDefinition`, and update cadence in `UPGXEnvironmentTickProfile`.
- **Gameplay Tag prefixes:** `PGX.Environment`.

## 5. Maturity & Known Limits

- **Maturity group:** Structured previews (`11` public headers, runtime module only).
- **Preview limits:** Limited editor and Blueprint facade coverage; visual/material/audio reactions to environment values remain the project's responsibility.

## 6. Minimal Usage Pattern

1. Add `PGXEnvironmentRuntime` to `.Build.cs` and author `UPGXEnvironmentConfig`, `UPGXEnvironmentVariable`, and `UPGXEnvironmentZoneDefinition` assets.
2. Resolve `UPGXEnvironmentSubsystem` via `FPGXSubsystemResolver`.
3. Register zones cleanly on startup/spawn, query clamped variable values and severity states, and unregister zones on actor/world teardown.

## 7. Verification & Tests

- **Declared automation tests:** `22` tests under `PGX.Environment`.
- **Command:** `Automation RunTests PGX.Environment; Quit`.

## 8. Common AI Agent Pitfalls

- Passing unclamped or non-finite variable values/modifiers without respecting `UPGXEnvironmentVariable` bounds.
- Leaving registered zones dangling across world teardown or actor destruction.
- Assuming a `PGXEnvironmentEditor` module or built-in Niagara/weather visuals exist in this preview.
