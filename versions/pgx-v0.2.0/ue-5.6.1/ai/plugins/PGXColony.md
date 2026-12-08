# PGXColony — AI Plugin Reference

## 1. Scope & Non-Goals

- **Implemented responsibility:** Survivor registry, typed handles, configuration Data Assets, settings, and Gameplay Tag definitions for colony-style games.
- **Non-goals:** Does **not** implement settlement simulation, colony policies, survivor needs/moods, job assignment, or economy ticks in this preview.

## 2. Modules & Dependencies

![PGXColony: 1 declared module and 1 enabled plugin dependency in its descriptor. This is not an execution order.](../../docs/diagrams/en/pgxcolony.svg)

[Open the full diagram](../../docs/diagrams/en/pgxcolony.svg) · [Editable Mermaid source](../../docs/diagrams/en/pgxcolony.mmd)

Plugin guides: [English](../../docs/plugins/pgxcolony/README.md) · [Español](../../docs/plugins/pgxcolony/README.es.md).


- **Descriptor:** `Plugins/PGXColony/PGXColony.uplugin` (version `0.0.1`, maturity group: `Structured previews`).
- **Runtime modules:** `PGXColonyRuntime`.
- **Editor / tooling modules:** none.
- **Plugin dependencies:** `PGXCore`.
- **PGX module dependencies:** `PGXCoreRuntime`.

## 3. Verified Entry Points

- **Subsystem:** `UPGXColonySubsystem` (`Plugins/PGXColony/Source/PGXColonyRuntime/Public/PGXColonySubsystem.h`).
- **Configuration & Settings:** `UPGXColonyConfig` (`Plugins/PGXColony/Source/PGXColonyRuntime/Public/PGXColonyConfig.h`), `UPGXColonySettings` (`Plugins/PGXColony/Source/PGXColonyRuntime/Public/PGXColonySettings.h`).
- **Types & Test Utility:** `FPGXColonyResult` (`Plugins/PGXColony/Source/PGXColonyRuntime/Public/PGXColonyTypes.h`), `UPGXColonyTestUtility`.

## 4. Extension Contracts

- **Survivor handles & registry:** Register and query survivor records through `UPGXColonySubsystem` using handles and `PGX.Colony.*` tags; implement game-specific simulation loops in your game module.
- **Gameplay Tag prefixes:** `PGX.Colony`.

## 5. Maturity & Known Limits

- **Maturity group:** Structured previews (`7` public headers, runtime module only, no editor module).
- **Preview limits:** Registry and data structures only—no settlement simulation, policy engine, survivor needs, or job scheduler (see `docs/plugins/catalog.md` and `KNOWN_ISSUES.md`).

## 6. Minimal Usage Pattern

1. Add `PGXColonyRuntime` to `.Build.cs` and configure `UPGXColonyConfig`.
2. Resolve `UPGXColonySubsystem` via `FPGXSubsystemResolver`.
3. Register survivor entries and inspect `FPGXColonyResult` while keeping custom simulation ticks in your game module.

## 7. Verification & Tests

- **Declared automation tests:** `7` tests under `PGX.Colony`.
- **Command:** `Automation RunTests PGX.Colony; Quit`.

## 8. Common AI Agent Pitfalls

- Expecting `PGXColony` to simulate survivor hunger/morale, build queues, or autonomous job scheduling out of the box.
- Assuming a `PGXColonyEditor` module exists (this plugin has `PGXColonyRuntime` only).
- Coupling `PGXColonyRuntime` directly to `PGXInventoryRuntime`, `PGXTradeRuntime`, or `PGXAIRuntime` instead of coordinating via `PGXCore` messages.
