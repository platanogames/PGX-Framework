# PGXInput — AI Plugin Reference

## 1. Scope & Non-Goals

- **Implemented responsibility:** Enhanced Input mapping-context application with priority and exclusivity rules, tagged action input buffering (`UPGXInputBuffer`), and manual input-device override tracking.
- **Non-goals:** Does **not** provide runtime key-rebinding UI or automatic hardware device detection.

## 2. Modules & Dependencies

![PGXInput: 2 declared modules and 2 enabled plugin dependencies in its descriptor. This is not an execution order.](../../docs/diagrams/en/pgxinput.svg)

[Open the full diagram](../../docs/diagrams/en/pgxinput.svg) · [Editable Mermaid source](../../docs/diagrams/en/pgxinput.mmd)

Plugin guides: [English](../../docs/plugins/pgxinput/README.md) · [Español](../../docs/plugins/pgxinput/README.es.md).


- **Descriptor:** `Plugins/PGXInput/PGXInput.uplugin` (version `0.0.1`, maturity group: `Functional previews`).
- **Runtime modules:** `PGXInputRuntime`.
- **Editor / tooling modules:** `PGXInputEditor` (`Editor`).
- **Plugin dependencies:** `EnhancedInput`, `PGXCore`.
- **PGX module dependencies:** `PGXCoreRuntime` (runtime), `PGXCoreEditor` (editor).

## 3. Verified Entry Points

- **Subsystems:** `UPGXInputSubsystem` (`Plugins/PGXInput/Source/PGXInputRuntime/Public/PGXInputSubsystem.h`), `UPGXInputDeviceManager` (`Plugins/PGXInput/Source/PGXInputRuntime/Public/PGXInputDeviceManager.h`).
- **Input Buffer:** `UPGXInputBuffer` (`Plugins/PGXInput/Source/PGXInputRuntime/Public/PGXInputBuffer.h`).
- **Configuration & Settings:** `UPGXInputConfig`, `UPGXInputContext`, `UPGXInputSettings` (`Plugins/PGXInput/Source/PGXInputRuntime/Public/PGXInputSettings.h`).
- **Blueprint & Types:** `UPGXInputBlueprintLibrary`, `FPGXInputContextResult` (`Plugins/PGXInput/Source/PGXInputRuntime/Public/PGXInputTypes.h`).
- **Editor Inspector:** `SPGXInputInspector` (`Plugins/PGXInput/Source/PGXInputEditor/Public/Inspector/SPGXInputInspector.h`).

## 4. Extension Contracts

- **Context assets:** Describe Enhanced Input mapping contexts and exclusivity policies in `UPGXInputContext` / `UPGXInputConfig`.
- **Action buffering:** Record and consume Gameplay-Tag-keyed actions via `UPGXInputBuffer` (demonstrated in `Samples/PGXDemo/README.md`).
- **Gameplay Tag prefixes:** `PGX.Input`.

## 5. Maturity & Known Limits

- **Maturity group:** Functional previews (`12` public headers; `UPGXInputBuffer` exercised in `Samples/PGXDemo`).
- **Preview limits:** `UPGXInputSettings::ActiveConfig` is currently a reserved settings shape and is **not** auto-consumed by runtime startup (see `Samples/PGXDemo/README.md`). No key rebinding or automatic device detection.

## 6. Minimal Usage Pattern

1. Enable `EnhancedInput` and `PGXInput` in `.uproject`, and add `PGXInputRuntime` to `.Build.cs`.
2. Use `UPGXInputBuffer` to record tagged inputs with valid finite timestamps and consume them inside your gameplay action window.
3. Use `UPGXInputSubsystem` to push/pop `UPGXInputContext` assets explicitly per `ULocalPlayer` (respecting shared context refcounting).

## 7. Verification & Tests

- **Declared automation tests:** `22` tests under `PGX.Input`.
- **Command:** `Automation RunTests PGX.Input; Quit`.

## 8. Common AI Agent Pitfalls

- Assuming setting `UPGXInputSettings::ActiveConfig` automatically activates Enhanced Input mapping contexts at runtime (it is currently reserved; see `Samples/PGXDemo/README.md`).
- Passing `NaN`, `Inf`, or negative timestamps/window durations into `UPGXInputBuffer` (strict IEEE-754 finite checks reject them).
- Removing a shared Enhanced Input mapping context without going through `UPGXInputSubsystem` refcounting and per-`ULocalPlayer` teardown.
- Forgetting to enable Unreal's `EnhancedInput` plugin in `.uproject`.
