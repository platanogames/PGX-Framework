# PGXGameFlow

**English** · [Español](README.es.md) · [Plugin catalog](../catalog.md)

Multi-channel Gameplay Tag state machine, rules, history and session state.

## Architecture: modules and dependencies

![PGXGameFlow: 2 declared modules and 1 enabled plugin dependency in its descriptor. This is not an execution order.](../../diagrams/en/pgxgameflow.svg)

[Open the full diagram](../../diagrams/en/pgxgameflow.svg) · [Editable Mermaid source](../../diagrams/en/pgxgameflow.mmd)

A solid line identifies a module declared by this plugin and its Unreal type; a dotted line identifies an enabled plugin dependency. These are not calls or a startup sequence.

| Module | Unreal type | Declared phase |
|---|---|---|
| `PGXGameFlowRuntime` | Runtime | Default |
| `PGXGameFlowEditor` | Editor | Default |

Plugin dependencies: `PGXCore`.

## Scope and limits

APIs may change during the preview.

Rules are looked up for the exact source state. If there is no matching rule, **the rule check passes**; a configured allowlist can restrict the destination and a matching veto rejects it. Channel, redundant-state and queue checks still apply. Passing the rule check is not the same as applying the transition.

## Entry points

Paths are relative to the project or source-package root:

- `UPGXGameFlowSubsystem` — `Plugins/PGXGameFlow/Source/PGXGameFlowRuntime/Public/PGXGameFlowSubsystem.h`.
- `UPGXLevelTransitionSubsystem` — `Plugins/PGXGameFlow/Source/PGXGameFlowRuntime/Public/PGXLevelTransitionSubsystem.h`.
- `UPGXSessionManager` — `Plugins/PGXGameFlow/Source/PGXGameFlowRuntime/Public/PGXSessionManager.h`.

## GameFlow: do the rules allow this destination?

The rule is looked up for the source state. With no rule, this check passes. A configured allowlist or a matching veto can reject the transition. Passing does not guarantee application.

![The rule is looked up for the source state. With no rule, this check passes. A configured allowlist or a matching veto can reject the transition. Passing does not guarantee application.](../../diagrams/en/gameflow-reglas.svg)

[Open the full diagram](../../diagrams/en/gameflow-reglas.svg) · [Editable Mermaid source](../../diagrams/en/gameflow-reglas.mmd)

## Demo: when does an interaction count?

The demo chooses the next number, GameFlow validates the state and Save persists the data. The counter is confirmed only when saving succeeds. On failure it restores the prior value and requests the previous state when applicable.

![The demo chooses the next number, GameFlow validates the state and Save persists the data. The counter is confirmed only when saving succeeds. On failure it restores the prior value and requests the previous state when applicable.](../../diagrams/en/demo-contador.svg)

[Open the full diagram](../../diagrams/en/demo-contador.svg) · [Editable Mermaid source](../../diagrams/en/demo-contador.mmd)

Detailed API reference: [PGXGameFlow](../../../ai/plugins/PGXGameFlow.md). The package descriptor is `Plugins/PGXGameFlow/PGXGameFlow.uplugin`.
