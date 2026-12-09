# PGXUI — AI Plugin Reference

## 1. Scope & Non-Goals

- **Implemented responsibility:** Screen-stack state management, modal LIFO focus tracking, notification queue profiles, HUD state synchronization, and widget-pool state services.
- **Non-goals:** Does **not** automatically instantiate, add-to-viewport, or present UMG/CommonUI widgets on screen—your project owns concrete `UUserWidget` presentation.

## 2. Modules & Dependencies

![PGXUI: 2 declared modules and 1 enabled plugin dependency in its descriptor. This is not an execution order.](../../docs/diagrams/en/pgxui.svg)

[Open the full diagram](../../docs/diagrams/en/pgxui.svg) · [Editable Mermaid source](../../docs/diagrams/en/pgxui.mmd)

Plugin guides: [English](../../docs/plugins/pgxui/README.md) · [Español](../../docs/plugins/pgxui/README.es.md).


- **Descriptor:** `Plugins/PGXUI/PGXUI.uplugin` (version `0.0.1`, maturity group: `Structured previews`).
- **Runtime modules:** `PGXUIRuntime`.
- **Editor / tooling modules:** `PGXUIEditor` (`Editor`).
- **Plugin dependencies:** `PGXCore`.
- **PGX module dependencies:** `PGXCoreRuntime` (runtime), `PGXCoreEditor` (editor).

## 3. Verified Entry Points

- **Subsystem:** `UPGXUISubsystem` (`Plugins/PGXUI/Source/PGXUIRuntime/Public/PGXUISubsystem.h`).
- **Data Assets & Settings:** `UPGXUIConfig`, `UPGXScreenDefinition`, `UPGXNotificationProfile`, `UPGXWidgetPoolProfile`, `UPGXUISettings`.
- **Managers & Base Classes:** `Plugins/PGXUI/Source/PGXUIRuntime/Public/PGXScreenManager.h`, `Plugins/PGXUI/Source/PGXUIRuntime/Public/PGXNotificationManager.h`, `Plugins/PGXUI/Source/PGXUIRuntime/Public/PGXScreen.h`, `Plugins/PGXUI/Source/PGXUIRuntime/Public/PGXHUDBase.h`, `Plugins/PGXUI/Source/PGXUIRuntime/Public/PGXHUDStateSync.h`, `Plugins/PGXUI/Source/PGXUIRuntime/Public/PGXLoadingScreen.h`.
- **Blueprint & Types:** `UPGXUIBlueprintLibrary`, `UPGXUITestUtility`, `FPGXUINotificationRequest`, `FPGXUIResult`.
- **Editor Inspector:** `SPGXUIInspector` (`Plugins/PGXUI/Source/PGXUIEditor/Public/Inspector/SPGXUIInspector.h`).

## 4. Extension Contracts

- **Data-driven screens & notifications:** Declare logical screens in `UPGXScreenDefinition`, notification channels in `UPGXNotificationProfile`, and pooling policies in `UPGXWidgetPoolProfile`.
- **Modal layer focus:** Push/pop modal screens through `UPGXUISubsystem` to maintain deterministic LIFO focus order while your UI layer renders concrete UMG widgets.
- **Gameplay Tag prefixes:** `PGX.UI`.

## 5. Maturity & Known Limits

- **Maturity group:** Structured previews (`21` public headers).
- **Preview limits:** State service only—does not automatically instantiate or present UMG widgets (see `docs/plugins/catalog.md` and `KNOWN_ISSUES.md`).

## 6. Minimal Usage Pattern

1. Add `PGXUIRuntime` to `.Build.cs` and author `UPGXUIConfig` + `UPGXScreenDefinition` assets.
2. Resolve `UPGXUISubsystem` via `FPGXSubsystemResolver`.
3. Push/pop screen definitions and submit `FPGXUINotificationRequest` items while binding your concrete `UUserWidget` / HUD layer to subsystem delegates.

## 7. Verification & Tests

- **Declared automation tests:** `20` tests under `PGX.UI`.
- **Command:** `Automation RunTests PGX.UI; Quit`.

## 8. Common AI Agent Pitfalls

- Expecting `UPGXUISubsystem` to spawn and attach `UUserWidget` instances to the viewport automatically without game-side widget presentation code.
- Breaking modal layer LIFO focus restoration by removing active modal layers out of order.
- Writing headless `-NullRHI` tests that require a live Slate viewport or hardware window handle without guarding Slate initialization.
