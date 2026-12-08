# PGXTutorials

**English** · [Español](README.es.md) · [Plugin catalog](../catalog.md)

Editor tutorial hub, overlays and guided actions.

## Architecture: modules and dependencies

![PGXTutorials: 1 declared module and 2 enabled plugin dependencies in its descriptor. This is not an execution order.](../../diagrams/en/pgxtutorials.svg)

[Open the full diagram](../../diagrams/en/pgxtutorials.svg) · [Editable Mermaid source](../../diagrams/en/pgxtutorials.mmd)

A solid line identifies a module declared by this plugin and its Unreal type; a dotted line identifies an enabled plugin dependency. These are not calls or a startup sequence.

| Module | Unreal type | Declared phase |
|---|---|---|
| `PGXTutorialsEditor` | Editor | Default |

Plugin dependencies: `PGXCore`, `EditorScriptingUtilities`.

## Scope and limits

No stable public extension headers claimed in this preview.

Detailed API reference: [PGXTutorials](../../../ai/plugins/PGXTutorials.md). The package descriptor is `Plugins/PGXTutorials/PGXTutorials.uplugin`.
