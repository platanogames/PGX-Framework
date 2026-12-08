# PGXScaffold

**English** · [Español](README.es.md) · [Plugin catalog](../catalog.md)

Project analysis, templates, build plans, validation, transactional execution and rollback.

## Architecture: modules and dependencies

![PGXScaffold: 1 declared module and 1 enabled plugin dependency in its descriptor. This is not an execution order.](../../diagrams/en/pgxscaffold.svg)

[Open the full diagram](../../diagrams/en/pgxscaffold.svg) · [Editable Mermaid source](../../diagrams/en/pgxscaffold.mmd)

A solid line identifies a module declared by this plugin and its Unreal type; a dotted line identifies an enabled plugin dependency. These are not calls or a startup sequence.

| Module | Unreal type | Declared phase |
|---|---|---|
| `PGXScaffoldEditor` | Editor | Default |

Plugin dependencies: `PGXCore`.

## Scope and limits

Generated output still requires project review.

Detailed API reference: [PGXScaffold](../../../ai/plugins/PGXScaffold.md). The package descriptor is `Plugins/PGXScaffold/PGXScaffold.uplugin`.
