# PGXAI — AI Plugin Reference

## 1. Scope & Non-Goals

- **Implemented responsibility:** In-game AI agent registry, Behavior Tree dispatch/status hooks, base AI controller/task/decorator types, and early perception/state-machine/squad scaffolding.
- **Non-goals:** `PGXAI` is for **in-game NPC/agent runtime** inside Unreal Engine—it is **not** an LLM or AI coding assistant. Full perception pipelines, planning, state-machine execution, and squad orchestration are not complete in this preview.

## 2. Modules & Dependencies

![PGXAI: 2 declared modules and 1 enabled plugin dependency in its descriptor. This is not an execution order.](../../docs/diagrams/en/pgxai.svg)

[Open the full diagram](../../docs/diagrams/en/pgxai.svg) · [Editable Mermaid source](../../docs/diagrams/en/pgxai.mmd)

Plugin guides: [English](../../docs/plugins/pgxai/README.md) · [Español](../../docs/plugins/pgxai/README.es.md).


- **Descriptor:** `Plugins/PGXAI/PGXAI.uplugin` (version `0.0.1`, maturity group: `Structured previews`).
- **Runtime modules:** `PGXAIRuntime`.
- **Editor / tooling modules:** `PGXAIEditor` (`Editor`).
- **Plugin dependencies:** `PGXCore`.
- **PGX module dependencies:** `PGXCoreRuntime` (runtime), `PGXCoreEditor` (editor).

## 3. Verified Entry Points

- **Subsystem & Component:** `UPGXAISubsystem` (`Plugins/PGXAI/Source/PGXAIRuntime/Public/PGXAISubsystem.h`), `UPGXPerceptionComponent` (`Plugins/PGXAI/Source/PGXAIRuntime/Public/PGXPerceptionComponent.h`).
- **Configuration & Settings:** `UPGXAIConfig` (`Plugins/PGXAI/Source/PGXAIRuntime/Public/PGXAIConfig.h`), `UPGXAISettings` (`Plugins/PGXAI/Source/PGXAIRuntime/Public/PGXAISettings.h`).
- **Base AI Types & Blueprint:** `Plugins/PGXAI/Source/PGXAIRuntime/Public/PGXAIController_Base.h`, `Plugins/PGXAI/Source/PGXAIRuntime/Public/PGXBTTask_Base.h`, `Plugins/PGXAI/Source/PGXAIRuntime/Public/PGXBTDecorator_Base.h`, `Plugins/PGXAI/Source/PGXAIRuntime/Public/PGXAIStateMachine.h`, `Plugins/PGXAI/Source/PGXAIRuntime/Public/PGXSquadManager.h`, `UPGXAIBlueprintLibrary`, `FPGXAIResult`, `FPGXAIPerceptionEvent`.
- **Editor Inspector:** `SPGXAIInspector` (`Plugins/PGXAI/Source/PGXAIEditor/Public/Inspector/SPGXAIInspector.h`).

## 4. Extension Contracts

- **Agent registration:** Register/query managed agents through `UPGXAISubsystem` and subclass base controller/BT nodes only after verifying their concrete implementation in source.
- **Gameplay Tag prefixes:** `PGX.AI`.

## 5. Maturity & Known Limits

- **Maturity group:** Structured previews (`16` public headers).
- **Preview limits:** Agent registry and BT dispatch/status exist; perception, planning, state-machine, and squad orchestration remain incomplete (see `docs/plugins/catalog.md` and `KNOWN_ISSUES.md`). Do not present preview scaffolding headers as complete runtime AI behavior.

## 6. Minimal Usage Pattern

1. Add `PGXAIRuntime` to `.Build.cs` and configure `UPGXAIConfig`.
2. Resolve `UPGXAISubsystem` via `FPGXSubsystemResolver`.
3. Inspect the specific `.cpp` bodies behind `PGXAIController_Base.h`, `PGXPerceptionComponent.h`, `PGXAIStateMachine.h`, or `PGXSquadManager.h` before depending on them in gameplay code.

## 7. Verification & Tests

- **Declared automation tests:** `10` tests under `PGX.AI`.
- **Command:** `Automation RunTests PGX.AI; Quit`.

## 8. Common AI Agent Pitfalls

- Confusing `PGXAI` (in-game NPC runtime preview) with AI coding assistant tooling or LLM integration.
- Assuming `PGXSquadManager`, `PGXAIStateMachine`, or `UPGXPerceptionComponent` implement complete tactical planning or sensory simulation without reading their `.cpp` implementations first.
- Ignoring headless/teardown guards when spawning AI controllers in standalone test worlds.
