# PGXAbility — AI Plugin Reference

## 1. Scope & Non-Goals

- **Implemented responsibility:** Experimental Gameplay Ability System (GAS) facades for granting/activating abilities, bridging attributes, and applying gameplay effects through PGX-aligned configuration and components.
- **Non-goals:** Projects still own `FGameplayAbilityActorInfo` initialization, replication policy, prediction keys, and game-specific `UAttributeSet` / `UGameplayAbility` designs.

## 2. Modules & Dependencies

![PGXAbility: 2 declared modules and 2 enabled plugin dependencies in its descriptor. This is not an execution order.](../../docs/diagrams/en/pgxability.svg)

[Open the full diagram](../../docs/diagrams/en/pgxability.svg) · [Editable Mermaid source](../../docs/diagrams/en/pgxability.mmd)

Plugin guides: [English](../../docs/plugins/pgxability/README.md) · [Español](../../docs/plugins/pgxability/README.es.md).


- **Descriptor:** `Plugins/PGXAbility/PGXAbility.uplugin` (version `0.0.1`, maturity group: `Functional previews`).
- **Runtime modules:** `PGXAbilityRuntime`.
- **Editor / tooling modules:** `PGXAbilityEditor` (`Editor`).
- **Plugin dependencies:** `GameplayAbilities`, `PGXCore`.
- **PGX module dependencies:** `PGXCoreRuntime` (runtime), `PGXCoreEditor` (editor).

## 3. Verified Entry Points

- **Subsystem & Component:** `UPGXAbilitySubsystem` (`Plugins/PGXAbility/Source/PGXAbilityRuntime/Public/PGXAbilitySubsystem.h`), `UPGXAbilityComponent` (`Plugins/PGXAbility/Source/PGXAbilityRuntime/Public/PGXAbilityComponent.h`).
- **Facades & Bridges:** `Plugins/PGXAbility/Source/PGXAbilityRuntime/Public/PGXAbilityFacade.h`, `Plugins/PGXAbility/Source/PGXAbilityRuntime/Public/PGXAttributeFacade.h`, `Plugins/PGXAbility/Source/PGXAbilityRuntime/Public/PGXAttributeBridge.h`, `Plugins/PGXAbility/Source/PGXAbilityRuntime/Public/PGXEffectFacade.h`.
- **Configuration & Blueprint:** `UPGXAbilityConfig`, `UPGXAbilitySettings`, `UPGXAbilityBlueprintLibrary`, `UPGXAbilityTestUtility`, `FPGXAbilityResult`.
- **Editor Inspector:** `SPGXAbilityPanel` (`Plugins/PGXAbility/Source/PGXAbilityEditor/Public/Panel/SPGXAbilityPanel.h`).

## 4. Extension Contracts

- **Component integration:** Attach `UPGXAbilityComponent` alongside your actor's `UAbilitySystemComponent` and configure defaults via `UPGXAbilityConfig` / `UPGXAbilitySettings`.
- **Class Override:** Subclass `UPGXAbilitySubsystem` where custom ability registry or orchestration hooks are required; resolve with `FPGXSubsystemResolver`.
- **Gameplay Tag prefixes:** `PGX.Ability`.

## 5. Maturity & Known Limits

- **Maturity group:** Functional previews (`15` public headers).
- **Preview limits:** Experimental GAS facade only; multiplayer replication setup and `InitAbilityActorInfo` ownership remain the project's responsibility.

## 6. Minimal Usage Pattern

1. Enable `GameplayAbilities` and `PGXAbility` in `.uproject`, and add `PGXAbilityRuntime` to `.Build.cs`.
2. Attach `UPGXAbilityComponent` to an actor owning a configured `UAbilitySystemComponent`, or query `UPGXAbilitySubsystem` via `FPGXSubsystemResolver`.
3. Check `FPGXAbilityResult` on every grant, activation, attribute bridge, or effect call.

## 7. Verification & Tests

- **Declared automation tests:** `6` tests under `PGX.Ability` (plus `UPGXAbilityTestUtility::RunAllTests` for verification-dashboard checks).
- **Command:** `Automation RunTests PGX.Ability; Quit`.

## 8. Common AI Agent Pitfalls

- Forgetting to enable Unreal's `GameplayAbilities` plugin in `.uproject`.
- Assuming `UPGXAbilityComponent` replaces `InitAbilityActorInfo` or configures multiplayer GAS replication automatically.
- Triggering repeated `BeginPlay()` or tearing down actors without respecting `UPGXAbilityComponent` cleanup guards.
- Writing standalone GAS tests that create temporary worlds without `FScopedStandaloneWorldCleanup`.
