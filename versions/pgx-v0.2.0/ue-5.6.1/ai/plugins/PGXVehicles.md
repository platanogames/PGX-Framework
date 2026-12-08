# PGXVehicles — AI Plugin Reference

## 1. Scope & Non-Goals

- **Implemented responsibility:** Vehicle registry, vehicle definition Data Assets, and logical state operations for claiming, parking, refueling, and repairing vehicles.
- **Non-goals:** Does **not** implement Chaos Vehicle physics, driving controls, seat attachment, wheel simulation, or world-actor binding in this preview.

## 2. Modules & Dependencies

![PGXVehicles: 2 declared modules and 1 enabled plugin dependency in its descriptor. This is not an execution order.](../../docs/diagrams/en/pgxvehicles.svg)

[Open the full diagram](../../docs/diagrams/en/pgxvehicles.svg) · [Editable Mermaid source](../../docs/diagrams/en/pgxvehicles.mmd)

Plugin guides: [English](../../docs/plugins/pgxvehicles/README.md) · [Español](../../docs/plugins/pgxvehicles/README.es.md).


- **Descriptor:** `Plugins/PGXVehicles/PGXVehicles.uplugin` (version `0.0.1`, maturity group: `Structured previews`).
- **Runtime modules:** `PGXVehiclesRuntime`.
- **Editor / tooling modules:** `PGXVehiclesEditor` (`Editor`).
- **Plugin dependencies:** `PGXCore`.
- **PGX module dependencies:** `PGXCoreRuntime` (runtime), `PGXCoreEditor` (editor).

## 3. Verified Entry Points

- **Subsystem:** `UPGXVehiclesSubsystem` (`Plugins/PGXVehicles/Source/PGXVehiclesRuntime/Public/PGXVehiclesSubsystem.h`).
- **Data Asset & Types:** `UPGXVehicleDefinitionAsset`, `FPGXVehicleOperationRequest`, `FPGXVehicleResult` (`Plugins/PGXVehicles/Source/PGXVehiclesRuntime/Public/PGXVehiclesTypes.h`).
- **Editor Inspector:** `SPGXVehiclesInspector` (`Plugins/PGXVehicles/Source/PGXVehiclesEditor/Public/Inspector/SPGXVehiclesInspector.h`).

## 4. Extension Contracts

- **Vehicle definitions & state operations:** Author `UPGXVehicleDefinitionAsset` assets and dispatch claim/park/refuel/repair operations via `FPGXVehicleOperationRequest` against `UPGXVehiclesSubsystem`.
- **Gameplay Tag prefixes:** `PGX.Vehicles`.

## 5. Maturity & Known Limits

- **Maturity group:** Structured previews (`6` public headers).
- **Preview limits:** Registry and logical state operations only—no physics, driving input, or actor possession/world binding (see `docs/plugins/catalog.md` and `KNOWN_ISSUES.md`).

## 6. Minimal Usage Pattern

1. Add `PGXVehiclesRuntime` to `.Build.cs` and author `UPGXVehicleDefinitionAsset` assets.
2. Resolve `UPGXVehiclesSubsystem` via `FPGXSubsystemResolver`.
3. Register vehicles and execute `FPGXVehicleOperationRequest` transitions, inspecting `FPGXVehicleResult`, while your game's pawn/vehicle actors handle driving physics.

## 7. Verification & Tests

- **Declared automation tests:** `11` tests under `PGX.Vehicles`.
- **Command:** `Automation RunTests PGX.Vehicles; Quit`.

## 8. Common AI Agent Pitfalls

- Expecting `PGXVehicles` to depend on `ChaosVehiclesPlugin` or drive a wheeled pawn out of the box.
- Assuming claiming or parking a vehicle in `UPGXVehiclesSubsystem` automatically possesses a pawn or moves a world actor.
- Ignoring `FPGXVehicleResult` validation errors on fuel/health bounds or ownership state transitions.
