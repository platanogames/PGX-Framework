# Quickstart

[Español: primera práctica](quickstart.es.md).


> [!WARNING]
> PGX is a Development Preview. Use a tagged release, expect `0.x` API changes
> and read its known issues before integrating it into a project.

## Current verification boundary

PGX v0.2.0 covers Windows Editor and Shipping build evidence on UE 5.6.1, 5.7.4 and 5.8.4, with 421/421 public tests on each runtime. Sample launches were headless. Other platforms, untested patches, rendering and human input are not certified. See [Verification](../validation/verification.md).

## Install for evaluation

1. Prefer the version-specific artifact listed for `v0.2.0` on GitHub.
   GitHub automatic source archives contain the cumulative version catalog.
2. Close the Unreal Editor.
3. From the source archive root, copy the selected directories from `Plugins/` into
   your project's `Plugins/` directory without renaming them.
4. Include `PGXCore` and every dependency declared by the selected `.uplugin`
   files. The verified 26-plugin result does not validate arbitrary subsets.
5. Regenerate project files.
6. Build your editor target before opening the project.
7. Enable and configure one system at a time, keeping its settings and Data
   Assets under source control.

If Unreal reports a missing plugin or module, do not bypass the descriptor. Add
the declared dependency or disable the plugin that requires it.

## Open the example project

The demo chooses the next number, GameFlow validates the state and Save persists the data. The counter is confirmed only when saving succeeds. On failure it restores the prior value and requests the previous state when applicable.

![The demo chooses the next number, GameFlow validates the state and Save persists the data. The counter is confirmed only when saving succeeds. On failure it restores the prior value and requests the previous state when applicable.](../diagrams/en/demo-contador.svg)

[Open the full diagram](../diagrams/en/demo-contador.svg) · [Editable Mermaid source](../diagrams/en/demo-contador.mmd)


Open `Samples/PGXDemo/PGXDemo.uproject` to inspect the complete
constellation in a configured project. The example demonstrates Message,
GameFlow, Save and InputBuffer. The other 22 plugins are present for dependency,
loading and linking checks rather than runtime demonstrations.

## Suggested reading order

1. [Architecture overview](../architecture/overview.md)
2. [Modules and dependencies](../architecture/modules-and-dependencies.md)
3. [Plugin catalog](../plugins/catalog.md)
4. [Runtime flows](../architecture/runtime-flows.md)
5. [Verification boundary](../validation/verification.md)

## Report a result

Use a minimal project and record the PGX revision, Unreal Engine version,
platform, target, enabled plugins and exact reproduction steps. Remove private
project code, credentials, and unrelated logs before attaching a report.
