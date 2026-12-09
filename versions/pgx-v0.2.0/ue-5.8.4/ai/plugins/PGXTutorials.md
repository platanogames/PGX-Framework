# PGXTutorials — AI Plugin Reference

## 1. Scope & Non-Goals

- **Implemented responsibility:** In-editor guided tutorial hub, interactive Slate overlays, tracked tutorial asset helpers, and curated onboarding scripts for learning PGX inside the Unreal Editor.
- **Non-goals:** Editor-only onboarding plugin; claims **no** stable public C++ extension headers in this preview (`0` public headers). Never linked into runtime targets.

## 2. Modules & Dependencies

![PGXTutorials: 1 declared module and 2 enabled plugin dependencies in its descriptor. This is not an execution order.](../../docs/diagrams/en/pgxtutorials.svg)

[Open the full diagram](../../docs/diagrams/en/pgxtutorials.svg) · [Editable Mermaid source](../../docs/diagrams/en/pgxtutorials.mmd)

Plugin guides: [English](../../docs/plugins/pgxtutorials/README.md) · [Español](../../docs/plugins/pgxtutorials/README.es.md).


- **Descriptor:** `Plugins/PGXTutorials/PGXTutorials.uplugin` (version `0.1.0`, maturity group: `Editor and verification tools`).
- **Runtime modules:** none.
- **Editor / tooling modules:** `PGXTutorialsEditor` (`Editor`).
- **Plugin dependencies:** `EditorScriptingUtilities`, `PGXCore`.
- **PGX module dependencies:** `PGXCoreRuntime`, `PGXCoreEditor`.

## 3. Verified Entry Points

- **Public headers:** none (`0` public headers in `PGXTutorialsEditor`; all implementation currently lives under `Private/`).
- **Descriptor:** `Plugins/PGXTutorials/PGXTutorials.uplugin`.

## 4. Extension Contracts

- **No public C++ extension contract in `0.x`:** Do not `#include` private headers from `PGXTutorialsEditor` in external game or plugin modules.
- **Safe cleanup invariant:** Tutorial teardown removes only explicitly tracked tutorial-created assets (non-recursive), never deleting arbitrary project folders.
- **Gameplay Tag prefixes:** none.

## 5. Maturity & Known Limits

- **Maturity group:** Editor and verification tools (`0` public headers).
- **Preview limits:** Interactive editor UI tool only; headless `-NullRHI` runs skip interactive UI cleanly while still validating script catalog alignment and non-recursive cleanup logic.

## 6. Minimal Usage Pattern

1. Enable `EditorScriptingUtilities`, `PGXCore`, and `PGXTutorials` in an Unreal Editor project.
2. Launch tutorials interactively from the Unreal Editor UI (do not couple game C++ code to `PGXTutorialsEditor`).
3. Run the `PGX.Tutorials` headless automation filter to verify catalog integrity and cleanup safety.

## 7. Verification & Tests

- **Declared automation tests:** `10` tests under `PGX.Tutorials`.
- **Command:** `Automation RunTests PGX.Tutorials; Quit`.

## 8. Common AI Agent Pitfalls

- Inventing public headers or a tutorial subsystem include for `PGXTutorials` (there are `0` public headers in this preview).
- Forgetting to enable Unreal's `EditorScriptingUtilities` plugin when enabling `PGXTutorials`.
- Writing cleanup code that recursively deletes an entire `/Game/...` directory instead of removing only tracked tutorial assets.
- Assuming interactive tutorial overlays can execute unguarded under `-NullRHI`.
