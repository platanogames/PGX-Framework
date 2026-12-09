# PGXInteraction — AI Plugin Reference

## 1. Scope & Non-Goals

- **Implemented responsibility:** Explicit interactable target registry, spatial candidate filtering and ranking, condition evaluation, prompt snapshots, and interaction action lifecycle via actor component and interface contracts.
- **Non-goals:** Does **not** include an automatic line-trace, sphere-overlap, or camera raycast detector—your character/controller registers candidates explicitly.

## 2. Modules & Dependencies

![PGXInteraction: 2 declared modules and 1 enabled plugin dependency in its descriptor. This is not an execution order.](../../docs/diagrams/en/pgxinteraction.svg)

[Open the full diagram](../../docs/diagrams/en/pgxinteraction.svg) · [Editable Mermaid source](../../docs/diagrams/en/pgxinteraction.mmd)

Plugin guides: [English](../../docs/plugins/pgxinteraction/README.md) · [Español](../../docs/plugins/pgxinteraction/README.es.md).


- **Descriptor:** `Plugins/PGXInteraction/PGXInteraction.uplugin` (version `0.0.1`, maturity group: `Functional previews`).
- **Runtime modules:** `PGXInteractionRuntime`.
- **Editor / tooling modules:** `PGXInteractionEditor` (`Editor`).
- **Plugin dependencies:** `PGXCore`.
- **PGX module dependencies:** `PGXCoreRuntime` (runtime), `PGXCoreEditor` (editor).

## 3. Verified Entry Points

- **Component:** `UPGXInteractionComponent` (`Plugins/PGXInteraction/Source/PGXInteractionRuntime/Public/PGXInteractionComponent.h`).
- **Interface & Conditions:** `UPGXInteractable` / `IPGXInteractable` (`Plugins/PGXInteraction/Source/PGXInteractionRuntime/Public/PGXInteractable.h`), `UPGXInteractionCondition` (`Plugins/PGXInteraction/Source/PGXInteractionRuntime/Public/PGXInteractionCondition.h`).
- **Prompts & Blueprint:** `Plugins/PGXInteraction/Source/PGXInteractionRuntime/Public/PGXInteractionPrompt.h`, `UPGXInteractionBlueprintLibrary`, `FPGXInteractionActionRequest`, `FPGXInteractionQueryResult`, `FPGXInteractionResult`, `FPGXInteractionChangeEvent`.
- **Editor Inspector:** `SPGXInteractionPanel` (`Plugins/PGXInteraction/Source/PGXInteractionEditor/Public/Inspector/SPGXInteractionPanel.h`).

## 4. Extension Contracts

- **Interactable actors/components:** Implement `IPGXInteractable` (`UPGXInteractable`) on target actors/objects to expose availability, range, priority, and execution behavior.
- **Custom predicates:** Subclass `UPGXInteractionCondition` for reusable domain-specific eligibility checks.
- **Gameplay Tag prefixes:** `PGX.Interaction`.

## 5. Maturity & Known Limits

- **Maturity group:** Functional previews (`10` public headers).
- **Preview limits:** Component- and interface-driven (no global interaction subsystem). Your project drives candidate discovery (traces/overlaps) and renders prompt snapshots in UI.

## 6. Minimal Usage Pattern

1. Add `PGXInteractionRuntime` to `.Build.cs` and attach `UPGXInteractionComponent` to your interacting actor.
2. Implement `IPGXInteractable` on target world actors and register/unregister them from your game's overlap/trace detector.
3. Query ranked candidates or prompt snapshots and trigger actions through `UPGXInteractionComponent`, checking `FPGXInteractionResult`.

## 7. Verification & Tests

- **Declared automation tests:** `15` tests under `PGX.Interaction`.
- **Command:** `Automation RunTests PGX.Interaction; Quit`.

## 8. Common AI Agent Pitfalls

- Looking for a global interaction subsystem instead of attaching `UPGXInteractionComponent`.
- Expecting `UPGXInteractionComponent` to run automatic world traces/overlaps on `Tick` without explicit candidate registration.
- Passing non-finite (`NaN`/`Inf`) `MaxRange` values or assigning invalid transforms to real Unreal actors during tests (exercise the candidate filter API directly for non-finite tests; finite large-world coordinates go through normal registration/ranking).
- Mutating registered interactables re-entrantly inside condition evaluation without guarding state.
