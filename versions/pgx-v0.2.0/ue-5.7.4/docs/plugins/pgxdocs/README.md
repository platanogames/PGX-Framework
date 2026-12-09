# PGXDocs

**English** · [Español](README.es.md) · [Plugin catalog](../catalog.md)

Documentation roots, registry, Markdown rendering, tree/search/link validation, watching and editor viewer.

## Architecture: modules and dependencies

![PGXDocs: 2 declared modules and 1 enabled plugin dependency in its descriptor. This is not an execution order.](../../diagrams/en/pgxdocs.svg)

[Open the full diagram](../../diagrams/en/pgxdocs.svg) · [Editable Mermaid source](../../diagrams/en/pgxdocs.mmd)

A solid line identifies a module declared by this plugin and its Unreal type; a dotted line identifies an enabled plugin dependency. These are not calls or a startup sequence.

| Module | Unreal type | Declared phase |
|---|---|---|
| `PGXDocs` | Editor | Default |
| `PGXDocsEditor` | Editor | Default |

Plugin dependencies: `PGXCore`.

## Scope and limits

Automatic provider discovery is not yet a documented guarantee.

## Entry points

Paths are relative to the project or source-package root:

- `UPGXDocsSettings` — `Plugins/PGXDocs/Source/PGXDocs/Public/PGXDocsSettings.h`.

Detailed API reference: [PGXDocs](../../../ai/plugins/PGXDocs.md). The package descriptor is `Plugins/PGXDocs/PGXDocs.uplugin`.
