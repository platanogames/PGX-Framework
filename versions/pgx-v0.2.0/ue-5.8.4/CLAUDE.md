@AGENTS.md

# PGX Framework — Quick Pointer

Canonical instructions, architectural invariants, build/test commands, and task routing live in `AGENTS.md`.

Use progressive loading on every task:
1. Read `ai/manifest.json` (or `llms.txt`) to locate the exact plugins, modules, headers, and test prefixes.
2. Open only the relevant `ai/plugins/<Plugin>.md` sheet(s) and `skills/<workflow>/SKILL.md` guide(s).
3. Inspect the concrete `.uplugin`, `.Build.cs`, and `.h`/`.cpp` files before editing, and check `Samples/PGXDemo/README.md` for the minimal working reference.
