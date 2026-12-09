# PGXVersionControl — AI Plugin Reference

## 1. Scope & Non-Goals

- **Implemented responsibility:** Unreal Editor Source Control overlay providing local changelist storage, commit message tag/template validation, header/scope checks, and an editor inspector tab.
- **Non-goals:** Editor-only workflow overlay; does **not** replace Git/Perforce CLI workflows or override external repository permissions. Provider behavior depends on the active Unreal `ISourceControlProvider`.

## 2. Modules & Dependencies

![PGXVersionControl: 1 declared module and 1 enabled plugin dependency in its descriptor. This is not an execution order.](../../docs/diagrams/en/pgxversioncontrol.svg)

[Open the full diagram](../../docs/diagrams/en/pgxversioncontrol.svg) · [Editable Mermaid source](../../docs/diagrams/en/pgxversioncontrol.mmd)

Plugin guides: [English](../../docs/plugins/pgxversioncontrol/README.md) · [Español](../../docs/plugins/pgxversioncontrol/README.es.md).


- **Descriptor:** `Plugins/PGXVersionControl/PGXVersionControl.uplugin` (version `1.0.0`, maturity group: `Editor and verification tools`).
- **Runtime modules:** none.
- **Editor / tooling modules:** `PGXVersionControlEditor` (`Editor`).
- **Plugin dependencies:** `PGXCore`.
- **PGX module dependencies:** `PGXCoreRuntime`, `PGXCoreEditor`.

## 3. Verified Entry Points

- **Subsystem & Settings:** `UPGXSourceControlSubsystem` (`Plugins/PGXVersionControl/Source/PGXVersionControlEditor/Public/PGXSourceControlSubsystem.h`), `UPGXVersionControlSettings` (`Plugins/PGXVersionControl/Source/PGXVersionControlEditor/Public/PGXVersionControlSettings.h`).
- **Types:** `FPGXVersionControlOperationResult` (`Plugins/PGXVersionControl/Source/PGXVersionControlEditor/Public/PGXVersionControlTypes.h`).
- **Editor Inspector:** `Plugins/PGXVersionControl/Source/PGXVersionControlEditor/Public/Inspector/FPGXVersionControlInspectorTabSpawner.h`, `Plugins/PGXVersionControl/Source/PGXVersionControlEditor/Public/Inspector/SPGXVersionControlInspectorTab.h`.

## 4. Extension Contracts

- **Settings & validation:** Configure allowed commit tags, templates, and strict JSON settings (`UPGXVersionControlSettings::FromJson` enforces strict JSON booleans).
- **Atomic changelist persistence:** Changelist store writes atomically with path validation and quarantine handling for corrupt records.
- **Gameplay Tag prefixes:** none.

## 5. Maturity & Known Limits

- **Maturity group:** Editor and verification tools (`6` public headers).
- **Preview limits:** Live check-in/sync operations depend on whichever Unreal Source Control provider is active in the Editor; local validation and changelist tests run offline/headless.

## 6. Minimal Usage Pattern

1. Enable `PGXVersionControl` in an Unreal Editor project (never link `PGXVersionControlEditor` from a runtime game module).
2. Configure commit rules in `UPGXVersionControlSettings` and access `UPGXSourceControlSubsystem` from Editor tooling.
3. Inspect `FPGXVersionControlOperationResult` for structured validation or provider status feedback.

## 7. Verification & Tests

- **Declared automation tests:** `17` tests under `PGX.VersionControl`.
- **Command:** `Automation RunTests PGX.VersionControl; Quit`.

## 8. Common AI Agent Pitfalls

- Linking `PGXVersionControlEditor` into a runtime Game module.
- Passing non-boolean JSON strings/numbers to `UPGXVersionControlSettings::FromJson` (strict JSON boolean validation rejects coerced values).
- Passing unvalidated or traversing paths to the changelist store.
- Assuming an active Perforce/Git remote provider is connected during headless automation runs.
