# PGXCore — AI Plugin Reference

## 1. Scope & Non-Goals

- **Implemented responsibility:** Shared foundation for the PGX constellation—base subsystems (with Class Override Pattern), configuration Data Assets, DataTable-backed Data Registry, typed Gameplay Tag messages, event handlers, logging, trace, observability, object pooling/state, profile management, validation, and editor/developer primitives.
- **Non-goals:** Does not implement game mechanics, save-file I/O (`PGXSave`), state-machine rules (`PGXGameFlow`), or level loading presentation (`PGXLoading`).

## 2. Modules & Dependencies

![PGXCore: 5 declared modules and 1 enabled plugin dependency in its descriptor. This is not an execution order.](../../docs/diagrams/en/pgxcore.svg)

[Open the full diagram](../../docs/diagrams/en/pgxcore.svg) · [Editable Mermaid source](../../docs/diagrams/en/pgxcore.mmd)

Plugin guides: [English](../../docs/plugins/pgxcore/README.md) · [Español](../../docs/plugins/pgxcore/README.es.md).


- **Descriptor:** `Plugins/PGXCore/PGXCore.uplugin` (version `0.4.0`, maturity group: `Foundation`).
- **Runtime modules:** `PGXCoreRuntime`.
- **Editor / tooling modules:** `PGXCoreEditor` (`Editor`), `PGXCoreNodes` (`UncookedOnly`), `PGXCoreDeveloper` (`DeveloperTool`), `PGXRegistryEditor` (`Editor`).
- **Plugin dependencies:** `SlateIM`.
- **PGX module dependencies:** none (root of the dependency graph).

## 3. Verified Entry Points

- **Base subsystems (Class Override Pattern):** `UPGXGameInstanceSubsystem` (`Plugins/PGXCore/Source/PGXCoreRuntime/Public/Base/PGXGameInstanceSubsystem.h`), `UPGXWorldSubsystem` (`Plugins/PGXCore/Source/PGXCoreRuntime/Public/Base/PGXWorldSubsystem.h`), `UPGXEngineSubsystem` (`Plugins/PGXCore/Source/PGXCoreRuntime/Public/Base/PGXEngineSubsystem.h`).
- **Core runtime subsystems:** `UPGXMessageSubsystem` (`Plugins/PGXCore/Source/PGXCoreRuntime/Public/Messages/PGXMessageSubsystem.h`), `UPGXDataRegistrySubsystem` (`Plugins/PGXCore/Source/PGXCoreRuntime/Public/Registry/PGXDataRegistrySubsystem.h`), `UPGXEventHandlerSubsystem` (`Plugins/PGXCore/Source/PGXCoreRuntime/Public/EventHandler/PGXEventHandlerSubsystem.h`), `UPGXLogSubsystem` (`Plugins/PGXCore/Source/PGXCoreRuntime/Public/Subsystems/PGXLogSubsystem.h`), `UPGXConfigSubsystem` (`Plugins/PGXCore/Source/PGXCoreRuntime/Public/Subsystems/PGXConfigSubsystem.h`), `UPGXProfileSubsystem` (`Plugins/PGXCore/Source/PGXCoreRuntime/Public/Profile/PGXProfileSubsystem.h`), `UPGXObjectPoolSubsystem` (`Plugins/PGXCore/Source/PGXCoreRuntime/Public/Subsystems/PGXObjectPoolSubsystem.h`).
- **Utilities & test helpers:** `FPGXSubsystemResolver` (`Plugins/PGXCore/Source/PGXCoreRuntime/Public/Utils/FPGXSubsystemResolver.h`), `FScopedStandaloneWorldCleanup` (`Plugins/PGXCore/Source/PGXCoreRuntime/Public/Testing/PGXStandaloneWorldCleanup.h`), `FPGXConsoleCommandRegistry` (`Plugins/PGXCore/Source/PGXCoreDeveloper/Public/Console/PGXConsoleCommandRegistry.h`).
- **Data Assets & Blueprint libraries:** `UPGXDataAsset`, `UPGXConfigDataAsset`, `UPGXDataTableAsset`, `UPGXRegistryDefinition`, `UPGXBlueprintLibrary`, `UPGXMessageBlueprintLibrary`, `UPGXRegistryBlueprintLibrary`.

## 4. Extension Contracts

- **Core interfaces:** `UPGXConfigurable`, `UPGXInitializable`, `UPGXObservable`, `UPGXPoolable`, `UPGXProfileAware`, `UPGXSaveable`, `UPGXSimulatableInterface`, `UPGXTaggedRegistry`, `UPGXValidatable`.
- **Subclass overrides:** Subclass any `UPGX*Subsystem` in your game module; `ShouldCreateSubsystem()` yields automatically to concrete subclasses. Resolve via `FPGXSubsystemResolver`.
- **Bridge messages:** Cross-plugin requests flow through `FPGXMessage` and bridge structs in `Plugins/PGXCore/Source/PGXCoreRuntime/Public/Messages/PGXBridgeMessages.h`.
- **Gameplay Tag prefixes:** `PGX.Event`, `PGX.EventHandler`, `PGX.GameFlow`, `PGX.Log`, `PGX.Message`, `PGX.Profile`, `PGX.Save`, `PGX.State`, `PGX.System`, `PGX.Trace`.

## 5. Maturity & Known Limits

- **Maturity group:** Foundation (required base for the entire 26-plugin graph; `232` public headers across its 5 modules).
- **Preview limits:** Still in `0.x` Development Preview; public symbols may evolve before `1.0`. Do not link `PGXCoreEditor`, `PGXCoreNodes`, `PGXCoreDeveloper`, or `PGXRegistryEditor` into runtime game modules.

## 6. Minimal Usage Pattern

1. Add `PGXCoreRuntime` to your game module's `.Build.cs` dependencies.
2. Obtain `UPGXMessageSubsystem` via `FPGXSubsystemResolver::GetGISubsystem<UPGXMessageSubsystem>(World)` to publish and subscribe to typed `FGameplayTag` channels (see `Samples/PGXDemo/README.md`).
3. Author configuration in `UPGXConfigDataAsset` or `UPGXDataTableAsset` + `UPGXRegistryDefinition` assets rather than hardcoded paths.

## 7. Verification & Tests

- **Declared automation tests:** `36` tests across `PGX.Core`, `PGX.CoreEditor`, `PGX.Editor`, `PGX.Message`.
- **Command:** `Automation RunTests PGX.Core; Quit` (and `PGX.Message`, `PGX.CoreEditor`).

## 8. Common AI Agent Pitfalls

- Adding `"PGXCore"` instead of `"PGXCoreRuntime"` to `.Build.cs` (the plugin name is `PGXCore`; the runtime module name is `PGXCoreRuntime`).
- Calling `GetGameInstance()->GetSubsystem<T>()` directly instead of `FPGXSubsystemResolver` when a game uses the Class Override Pattern.
- Confusing `UPGXMessageSubsystem` (typed pub/sub channels with bounded re-entrancy) with `UPGXEventHandlerSubsystem` (data-driven event handlers).
- Allocating standalone `UWorld` instances in tests without `FScopedStandaloneWorldCleanup`, causing editor aborts on subsequent map loads.
- Leaving development console commands unguarded outside `#if !UE_BUILD_SHIPPING`.
