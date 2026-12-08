# PGXTrade

**English** · [Español](README.es.md) · [Plugin catalog](../catalog.md)

Offers, reputation, information, promises and transaction records.

## Architecture: modules and dependencies

![PGXTrade: 2 declared modules and 1 enabled plugin dependency in its descriptor. This is not an execution order.](../../diagrams/en/pgxtrade.svg)

[Open the full diagram](../../diagrams/en/pgxtrade.svg) · [Editable Mermaid source](../../diagrams/en/pgxtrade.mmd)

A solid line identifies a module declared by this plugin and its Unreal type; a dotted line identifies an enabled plugin dependency. These are not calls or a startup sequence.

| Module | Unreal type | Declared phase |
|---|---|---|
| `PGXTradeRuntime` | Runtime | Default |
| `PGXTradeEditor` | Editor | Default |

Plugin dependencies: `PGXCore`.

## Scope and limits

Does not transfer external items or currency.

## Entry points

Paths are relative to the project or source-package root:

- `UPGXTradeSubsystem` — `Plugins/PGXTrade/Source/PGXTradeRuntime/Public/PGXTradeSubsystem.h`.
- `UPGXTradeBlueprintLibrary` — `Plugins/PGXTrade/Source/PGXTradeRuntime/Public/PGXTradeBlueprintLibrary.h`.
- `UPGXTradeTestUtility` — `Plugins/PGXTrade/Source/PGXTradeRuntime/Public/PGXTradeTestUtility.h`.

Detailed API reference: [PGXTrade](../../../ai/plugins/PGXTrade.md). The package descriptor is `Plugins/PGXTrade/PGXTrade.uplugin`.
