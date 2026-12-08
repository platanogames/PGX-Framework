# PGXScaffold — AI Plugin Reference

## 1. Scope & Non-Goals

- **Implemented responsibility:** Project structure analysis, built-in and custom scaffold template registry, topological folder/file build-plan generation, pre-execution validation, transactional file creation, and rollback on failure.
- **Non-goals:** Editor-only code/asset scaffolding tool; generated output still requires developer review and compilation. Never linked into runtime targets.

## 2. Modules & Dependencies

![PGXScaffold: 1 declared module and 1 enabled plugin dependency in its descriptor. This is not an execution order.](../../docs/diagrams/en/pgxscaffold.svg)

[Open the full diagram](../../docs/diagrams/en/pgxscaffold.svg) · [Editable Mermaid source](../../docs/diagrams/en/pgxscaffold.mmd)

Plugin guides: [English](../../docs/plugins/pgxscaffold/README.md) · [Español](../../docs/plugins/pgxscaffold/README.es.md).


- **Descriptor:** `Plugins/PGXScaffold/PGXScaffold.uplugin` (version `0.2.0`, maturity group: `Editor and verification tools`).
- **Runtime modules:** none.
- **Editor / tooling modules:** `PGXScaffoldEditor` (`Editor`).
- **Plugin dependencies:** `PGXCore`.
- **PGX module dependencies:** `PGXCoreRuntime`, `PGXCoreEditor`.

## 3. Verified Entry Points

- **Analysis & Planning:** `Plugins/PGXScaffold/Source/PGXScaffoldEditor/Public/Core/PGXProjectAnalyzer.h`, `Plugins/PGXScaffold/Source/PGXScaffoldEditor/Public/Core/PGXBuildPlanGenerator.h`, `Plugins/PGXScaffold/Source/PGXScaffoldEditor/Public/Core/PGXHierarchyResolver.h`.
- **Templates, Validation & Execution:** `Plugins/PGXScaffold/Source/PGXScaffoldEditor/Public/Core/PGXScaffoldTemplateRegistry.h`, `Plugins/PGXScaffold/Source/PGXScaffoldEditor/Public/Templates/PGXBuiltInTemplates.h`, `Plugins/PGXScaffold/Source/PGXScaffoldEditor/Public/Core/PGXScaffoldValidator.h`, `Plugins/PGXScaffold/Source/PGXScaffoldEditor/Public/Core/PGXScaffoldExecutor.h`, `Plugins/PGXScaffold/Source/PGXScaffoldEditor/Public/Core/PGXScaffoldTypes.h`, `Plugins/PGXScaffold/Source/PGXScaffoldEditor/Public/Core/PGXScaffoldLogger.h`.

## 4. Extension Contracts

- **Templates:** Register new scaffold templates in `PGXScaffoldTemplateRegistry` using single-pass variable substitution (prevents recursive placeholder expansion).
- **Transactional execution:** Always validate a generated build plan via `PGXScaffoldValidator` before calling `PGXScaffoldExecutor`, which supports rollback if any step fails.
- **Gameplay Tag prefixes:** none.

## 5. Maturity & Known Limits

- **Maturity group:** Editor and verification tools (`10` public headers).
- **Preview limits:** Generated plugin/module/asset structures must still be reviewed, compiled, and verified against your project's Unreal Engine version.

## 6. Minimal Usage Pattern

1. Analyze target project layout with `PGXProjectAnalyzer`.
2. Build a plan from `PGXScaffoldTemplateRegistry` using `PGXBuildPlanGenerator` and validate it with `PGXScaffoldValidator`.
3. Execute transactionally via `PGXScaffoldExecutor` and inspect `PGXScaffoldLogger` output; verify rollback behavior in tests.

## 7. Verification & Tests

- **Declared automation tests:** `14` tests under `PGX.Scaffold`.
- **Command:** `Automation RunTests PGX.Scaffold; Quit`.

## 8. Common AI Agent Pitfalls

- Implementing multi-pass template substitution that accidentally expands user-supplied variable values containing `{{...}}` tokens.
- Creating child folders before parent folders (always rely on `PGXHierarchyResolver` topological ordering).
- Skipping `PGXScaffoldValidator` before executing disk writes or omitting rollback cleanup on partial failure.
- Treating scaffolded template classes as compiled/tested without building the target project.
