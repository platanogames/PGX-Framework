# PGXTrade — AI Plugin Reference

## 1. Scope & Non-Goals

- **Implemented responsibility:** Trade offers, faction/partner reputation records, tradeable information entries, fulfillment promises, and structured transaction history.
- **Non-goals:** Does **not** transfer external `PGXInventory` items or deduct/credit game currency balances automatically—your project binds transaction acceptance to inventory and economy mutations.

## 2. Modules & Dependencies

![PGXTrade: 2 declared modules and 1 enabled plugin dependency in its descriptor. This is not an execution order.](../../docs/diagrams/en/pgxtrade.svg)

[Open the full diagram](../../docs/diagrams/en/pgxtrade.svg) · [Editable Mermaid source](../../docs/diagrams/en/pgxtrade.mmd)

Plugin guides: [English](../../docs/plugins/pgxtrade/README.md) · [Español](../../docs/plugins/pgxtrade/README.es.md).


- **Descriptor:** `Plugins/PGXTrade/PGXTrade.uplugin` (version `0.0.1`, maturity group: `Functional previews`).
- **Runtime modules:** `PGXTradeRuntime`.
- **Editor / tooling modules:** `PGXTradeEditor` (`Editor`).
- **Plugin dependencies:** `PGXCore`.
- **PGX module dependencies:** `PGXCoreRuntime` (runtime), `PGXCoreEditor` (editor).

## 3. Verified Entry Points

- **Subsystem:** `UPGXTradeSubsystem` (`Plugins/PGXTrade/Source/PGXTradeRuntime/Public/PGXTradeSubsystem.h`).
- **Configuration & Settings:** `UPGXTradeConfig` (`Plugins/PGXTrade/Source/PGXTradeRuntime/Public/PGXTradeConfig.h`), `UPGXTradeSettings` (`Plugins/PGXTrade/Source/PGXTradeRuntime/Public/PGXTradeSettings.h`).
- **Blueprint & Types:** `UPGXTradeBlueprintLibrary`, `UPGXTradeTestUtility`, `FPGXTradeOfferRequest`, `FPGXTradeResult`, `FPGXTradeEventMessage` (`Plugins/PGXTrade/Source/PGXTradeRuntime/Public/PGXTradeTypes.h`).
- **Editor Inspector:** `SPGXTradeInspector` (`Plugins/PGXTrade/Source/PGXTradeEditor/Public/Inspector/SPGXTradeInspector.h`).

## 4. Extension Contracts

- **Offer & transaction lifecycle:** Submit `FPGXTradeOfferRequest` payloads to `UPGXTradeSubsystem`, inspect `FPGXTradeResult`, and subscribe to `FPGXTradeEventMessage` via `PGXCore` messages to settle inventory/currency atomically in your game module.
- **Gameplay Tag prefixes:** `PGX.Trade`.

## 5. Maturity & Known Limits

- **Maturity group:** Functional previews (`10` public headers).
- **Preview limits:** Bookkeeping and contract state only; no built-in currency ledger, UI vendor screen, or direct `PGXInventory` coupling.

## 6. Minimal Usage Pattern

1. Add `PGXTradeRuntime` to `.Build.cs` and configure `UPGXTradeConfig`.
2. Resolve `UPGXTradeSubsystem` via `FPGXSubsystemResolver`.
3. Create and evaluate offers, check `FPGXTradeResult`, and apply the corresponding item/currency mutations in your game layer on committed transactions.

## 7. Verification & Tests

- **Declared automation tests:** `13` tests under `PGX.Trade`.
- **Command:** `Automation RunTests PGX.Trade; Quit`.

## 8. Common AI Agent Pitfalls

- Expecting `UPGXTradeSubsystem` to deduct currency or move `PGXInventory` items automatically.
- Adding a direct runtime dependency from `PGXTradeRuntime` to `PGXInventoryRuntime` instead of coordinating through your game module or `PGXCore` messages.
- Calling trade operations before subsystem initialization or ignoring `FPGXTradeResult` validation failures.
