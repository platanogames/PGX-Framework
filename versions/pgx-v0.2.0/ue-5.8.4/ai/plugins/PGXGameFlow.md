# PGXGameFlow — AI Plugin Reference

## 1. Scope & Non-Goals

- **Implemented responsibility:** Multi-channel Gameplay Tag state machine, transition rules, state history, level-transition coordination, and session state management.
- **Non-goals:** Does not own level streaming UI (`PGXLoading`), save persistence (`PGXSave`), or game-specific menu widgets (`PGXUI`).

## 2. Modules & Dependencies

![PGXGameFlow: 2 declared modules and 1 enabled plugin dependency in its descriptor. This is not an execution order.](../../docs/diagrams/en/pgxgameflow.svg)

[Open the full diagram](../../docs/diagrams/en/pgxgameflow.svg) · [Editable Mermaid source](../../docs/diagrams/en/pgxgameflow.mmd)

Plugin guides: [English](../../docs/plugins/pgxgameflow/README.md) · [Español](../../docs/plugins/pgxgameflow/README.es.md).


- **Descriptor:** `Plugins/PGXGameFlow/PGXGameFlow.uplugin` (version `1.0.0`, maturity group: `Established preview systems`).
- **Runtime modules:** `PGXGameFlowRuntime`.
- **Editor / tooling modules:** `PGXGameFlowEditor` (`Editor`).
- **Plugin dependencies:** `PGXCore`.
- **PGX module dependencies:** `PGXCoreRuntime` (runtime), `PGXCoreEditor` (editor).

## 3. Verified Entry Points

- **Subsystems:** `UPGXGameFlowSubsystem` (`Plugins/PGXGameFlow/Source/PGXGameFlowRuntime/Public/PGXGameFlowSubsystem.h`), `UPGXLevelTransitionSubsystem` (`Plugins/PGXGameFlow/Source/PGXGameFlowRuntime/Public/PGXLevelTransitionSubsystem.h`), `UPGXSessionManager` (`Plugins/PGXGameFlow/Source/PGXGameFlowRuntime/Public/PGXSessionManager.h`).
- **Configuration & Settings:** `UPGXGameFlowConfig` (`Plugins/PGXGameFlow/Source/PGXGameFlowRuntime/Public/PGXGameFlowConfig.h`), `UPGXFlowRulesConfig` (`Plugins/PGXGameFlow/Source/PGXGameFlowRuntime/Public/PGXFlowRulesConfig.h`), `UPGXGameFlowSettings` (`Plugins/PGXGameFlow/Source/PGXGameFlowRuntime/Public/PGXGameFlowSettings.h`).
- **Blueprint & Types:** `UPGXGameFlowBlueprintLibrary`, `FPGXFlowResult` (`Plugins/PGXGameFlow/Source/PGXGameFlowRuntime/Public/PGXGameFlowTypes.h`).
- **Editor Inspector:** `SPGXGameFlowInspector` (`Plugins/PGXGameFlow/Source/PGXGameFlowEditor/Public/Inspector/SPGXGameFlowInspector.h`).

## 4. Extension Contracts

- **State channels & rules:** Author valid states and allowed transitions in `UPGXFlowRulesConfig` and bind them in `UPGXGameFlowConfig`.
- **Cross-plugin coordination:** Publishes typed state-change messages through `PGXCore` (`UPGXMessageSubsystem`) so `PGXPSO` and `PGXLoading` react without direct runtime dependencies.
- **Class Override:** Subclass `UPGXGameFlowSubsystem` for game-specific transition hooks; resolve polymorphically via `FPGXSubsystemResolver`.
- **Gameplay Tag prefixes:** `PGX.GameFlow`, `PGX.Loading`.

## 5. Maturity & Known Limits

- **Maturity group:** Established preview systems (`14` public headers; actively exercised in `Samples/PGXDemo`).
- **Preview limits:** APIs may still evolve during `0.x`. Rule lookup uses the exact source state. With no matching rule, the rule check passes; a configured allowlist or a matching veto can reject the destination. Other transition checks still apply.

## 6. Minimal Usage Pattern

1. Add `PGXGameFlowRuntime` to `.Build.cs` and configure `UPGXFlowRulesConfig` + `UPGXGameFlowConfig`.
2. Resolve `UPGXGameFlowSubsystem` via `FPGXSubsystemResolver::GetGISubsystem<UPGXGameFlowSubsystem>(World)`.
3. Request transitions using registered `FGameplayTag` states and inspect `FPGXFlowResult` before updating dependent game state (see `Samples/PGXDemo/README.md`).

## 7. Verification & Tests

- **Declared automation tests:** `17` tests under `PGX.GameFlow`.
- **Command:** `Automation RunTests PGX.GameFlow; Quit`.

## 8. Common AI Agent Pitfalls

- Assuming a state transition succeeded without checking `FPGXFlowResult` or rolling back when a subsequent `PGXSave` write fails (see `Samples/PGXDemo` rollback pattern).
- Relying on implicit project-wide flow rules inside automation tests instead of constructing an explicit local `UPGXFlowRulesConfig`.
- Coupling `PGXGameFlowRuntime` directly to `PGXLoadingRuntime` or `PGXPSORuntime` instead of using `PGXCore` messages.
- Inventing guessed rules DataAsset class names instead of using the verified `UPGXFlowRulesConfig`.
