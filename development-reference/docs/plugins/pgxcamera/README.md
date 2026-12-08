# PGXCamera

**English** · [Español](README.es.md) · [Plugin catalog](../catalog.md)

Camera mode and configuration state.

## Architecture: modules and dependencies

![PGXCamera: 2 declared modules and 1 enabled plugin dependency in its descriptor. This is not an execution order.](../../diagrams/en/pgxcamera.svg)

[Open the full diagram](../../diagrams/en/pgxcamera.svg) · [Editable Mermaid source](../../diagrams/en/pgxcamera.mmd)

A solid line identifies a module declared by this plugin and its Unreal type; a dotted line identifies an enabled plugin dependency. These are not calls or a startup sequence.

| Module | Unreal type | Declared phase |
|---|---|---|
| `PGXCameraRuntime` | Runtime | Default |
| `PGXCameraEditor` | Editor | PostEngineInit |

Plugin dependencies: `PGXCore`.

## Scope and limits

No blending, modifiers or collision resolution.

## Entry points

Paths are relative to the project or source-package root:

- `UPGXCameraSubsystem` — `Plugins/PGXCamera/Source/PGXCameraRuntime/Public/PGXCameraSubsystem.h`.
- `UPGXCameraComponent` — `Plugins/PGXCamera/Source/PGXCameraRuntime/Public/PGXCameraComponent.h`.

Detailed API reference: [PGXCamera](../../../ai/plugins/PGXCamera.md). The package descriptor is `Plugins/PGXCamera/PGXCamera.uplugin`.
