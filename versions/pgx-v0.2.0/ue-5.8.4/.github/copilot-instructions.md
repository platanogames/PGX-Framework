# PGX Framework — Workspace Assistant Instructions

Read `AGENTS.md` first for the complete PGX Framework architectural invariants, task-to-file routing table, and build/test commands.

## Progressive Loading Rules

1. Start from `ai/manifest.json` (or `llms.txt`) to discover plugins, modules, dependencies, public headers, and automation test prefixes. Never load all 26 plugins at once.
2. Open only the relevant `ai/plugins/<Plugin>.md` sheet(s) and the matching workflow guide under `skills/<workflow>/SKILL.md`.
3. Verify every class, header path, Gameplay Tag, and test filter against the real `.uplugin`, `.Build.cs`, and `.h`/`.cpp` files before proposing or applying edits.

## Core Guardrails

- Feature runtime modules depend inward on `PGXCore` and Unreal modules, never on sibling feature runtime modules; coordinate across plugins through `PGXCore` messages (`UPGXMessageSubsystem`) or shared core interfaces.
- Keep `Editor` / `UncookedOnly` / `DeveloperTool` modules strictly separated from runtime code, and guard non-Shipping commands and tests behind `#if !UE_BUILD_SHIPPING` / `#if WITH_DEV_AUTOMATION_TESTS`.
- Check `Samples/PGXDemo/README.md`, `docs/plugins/catalog.md`, and `KNOWN_ISSUES.md` before assuming preview capabilities or engine-version compatibility.
