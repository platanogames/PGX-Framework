# PGXCamera — AI Plugin Reference

## 1. Scope & Non-Goals

- **Implemented responsibility:** Structured camera mode definitions, configuration Data Assets, camera component shell, and camera mode/state bookkeeping in `UPGXCameraSubsystem`.
- **Non-goals:** Does **not** implement camera blending, active runtime modifier evaluation, spring-arm collision resolution, or player camera manager takeover in this preview.

## 2. Modules & Dependencies

![PGXCamera: 2 declared modules and 1 enabled plugin dependency in its descriptor. This is not an execution order.](../../docs/diagrams/en/pgxcamera.svg)

[Open the full diagram](../../docs/diagrams/en/pgxcamera.svg) · [Editable Mermaid source](../../docs/diagrams/en/pgxcamera.mmd)

Plugin guides: [English](../../docs/plugins/pgxcamera/README.md) · [Español](../../docs/plugins/pgxcamera/README.es.md).


- **Descriptor:** `Plugins/PGXCamera/PGXCamera.uplugin` (version `0.0.1`, maturity group: `Structured previews`).
- **Runtime modules:** `PGXCameraRuntime`.
- **Editor / tooling modules:** `PGXCameraEditor` (`Editor`).
- **Plugin dependencies:** `PGXCore`.
- **PGX module dependencies:** `PGXCoreRuntime` (runtime), `PGXCoreEditor` (editor).

## 3. Verified Entry Points

- **Subsystem & Component:** `UPGXCameraSubsystem` (`Plugins/PGXCamera/Source/PGXCameraRuntime/Public/PGXCameraSubsystem.h`), `UPGXCameraComponent` (`Plugins/PGXCamera/Source/PGXCameraRuntime/Public/PGXCameraComponent.h`).
- **Data Assets & Modifiers:** `UPGXCameraConfig` (`Plugins/PGXCamera/Source/PGXCameraRuntime/Public/PGXCameraConfig.h`), `UPGXCameraMode` (`Plugins/PGXCamera/Source/PGXCameraRuntime/Public/PGXCameraMode.h`), `Plugins/PGXCamera/Source/PGXCameraRuntime/Public/PGXCameraModifier_Base.h`.

## 4. Extension Contracts

- **Mode & config assets:** Author `UPGXCameraMode` and `UPGXCameraConfig` assets to represent named camera configurations in data, while keeping actual viewport blending/collision in your project's camera rig until later PGX releases.
- **Gameplay Tag prefixes:** none declared directly (uses project/core Gameplay Tags).

## 5. Maturity & Known Limits

- **Maturity group:** Structured previews (`7` public headers).
- **Preview limits:** State and configuration model only—no blending, modifiers, or collision resolution yet (see `docs/plugins/catalog.md` and `KNOWN_ISSUES.md`).

## 6. Minimal Usage Pattern

1. Add `PGXCameraRuntime` to `.Build.cs` and author `UPGXCameraConfig` / `UPGXCameraMode` assets.
2. Resolve `UPGXCameraSubsystem` via `FPGXSubsystemResolver` to track active camera mode state.
3. Read active mode parameters from your project's `APlayerCameraManager` or character camera component to apply actual transforms/blends.

## 7. Verification & Tests

- **Declared automation tests:** `11` tests under `PGX.Camera`.
- **Command:** `Automation RunTests PGX.Camera; Quit`.

## 8. Common AI Agent Pitfalls

- Expecting `UPGXCameraSubsystem` or `UPGXCameraComponent` to blend FOV/transforms or resolve wall collisions automatically in this preview.
- Assuming `PGXCameraModifier_Base.h` hooks into Unreal's `APlayerCameraManager` modifier stack automatically without reading the implementation.
- Claiming production-ready third-person/first-person camera behavior based solely on the presence of `UPGXCameraMode`.
