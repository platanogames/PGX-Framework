# PGXVersionControl

**English** · [Español](README.es.md) · [Plugin catalog](../catalog.md)

Unreal Source Control overlay for changelists, tags/templates, validation and inspection.

## Architecture: modules and dependencies

![PGXVersionControl: 1 declared module and 1 enabled plugin dependency in its descriptor. This is not an execution order.](../../diagrams/en/pgxversioncontrol.svg)

[Open the full diagram](../../diagrams/en/pgxversioncontrol.svg) · [Editable Mermaid source](../../diagrams/en/pgxversioncontrol.mmd)

A solid line identifies a module declared by this plugin and its Unreal type; a dotted line identifies an enabled plugin dependency. These are not calls or a startup sequence.

| Module | Unreal type | Declared phase |
|---|---|---|
| `PGXVersionControlEditor` | Editor | Default |

Plugin dependencies: `PGXCore`.

## Scope and limits

Provider behavior depends on the active Unreal source-control integration.

## Entry points

Paths are relative to the project or source-package root:

- `UPGXSourceControlSubsystem` — `Plugins/PGXVersionControl/Source/PGXVersionControlEditor/Public/PGXSourceControlSubsystem.h`.
- `UPGXVersionControlSettings` — `Plugins/PGXVersionControl/Source/PGXVersionControlEditor/Public/PGXVersionControlSettings.h`.

Detailed API reference: [PGXVersionControl](../../../ai/plugins/PGXVersionControl.md). The package descriptor is `Plugins/PGXVersionControl/PGXVersionControl.uplugin`.
