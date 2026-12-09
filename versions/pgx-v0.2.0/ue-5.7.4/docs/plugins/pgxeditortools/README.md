# PGXEditorTools

**English** · [Español](README.es.md) · [Plugin catalog](../catalog.md)

Integrated editor hub and inspectors for selected systems and registries.

## Architecture: modules and dependencies

![PGXEditorTools: 1 declared module and 8 enabled plugin dependencies in its descriptor. This is not an execution order.](../../diagrams/en/pgxeditortools.svg)

[Open the full diagram](../../diagrams/en/pgxeditortools.svg) · [Editable Mermaid source](../../diagrams/en/pgxeditortools.mmd)

A solid line identifies a module declared by this plugin and its Unreal type; a dotted line identifies an enabled plugin dependency. These are not calls or a startup sequence.

| Module | Unreal type | Declared phase |
|---|---|---|
| `PGXEditorToolsEditor` | Editor | Default |

Plugin dependencies: `PGXCore`, `PGXVersionControl`, `PGXGameFlow`, `PGXSave`, `PGXPSO`, `PGXLoading`, `PGXMGOS`, `PGXAudio`.

## Scope and limits

Editor-only aggregation layer.

Detailed API reference: [PGXEditorTools](../../../ai/plugins/PGXEditorTools.md). The package descriptor is `Plugins/PGXEditorTools/PGXEditorTools.uplugin`.
