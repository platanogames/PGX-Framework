# PGXCamera

[English](README.md) · **Español** · [Catálogo de plugins](../catalog.es.md)

Gestión del modo de cámara y su configuración.

## Arquitectura: módulos y dependencias

![PGXCamera: 2 módulos declarados y 1 dependencia de plugin habilitada en su descriptor. No es un orden de ejecución.](../../diagrams/es/pgxcamera.svg)

[Ampliar el diagrama](../../diagrams/es/pgxcamera.svg) · [Fuente Mermaid editable](../../diagrams/es/pgxcamera.mmd)

Una línea continua identifica un módulo del descriptor y su tipo Unreal; la discontinua identifica una dependencia de plugin habilitada. No son llamadas ni un orden de ejecución.

| Módulo | Tipo Unreal | Fase declarada |
|---|---|---|
| `PGXCameraRuntime` | Runtime | Default |
| `PGXCameraEditor` | Editor | PostEngineInit |

Dependencias de plugin: `PGXCore`.

## Alcance y límites

No hace mezclas de cámaras, modificadores ni resolución de colisiones.

## Puntos de entrada

Rutas relativas a la raíz del proyecto o del paquete de fuentes:

- `UPGXCameraSubsystem` — `Plugins/PGXCamera/Source/PGXCameraRuntime/Public/PGXCameraSubsystem.h`.
- `UPGXCameraComponent` — `Plugins/PGXCamera/Source/PGXCameraRuntime/Public/PGXCameraComponent.h`.

Referencia avanzada: [PGXCamera](../../../ai/plugins/PGXCamera.md). El descriptor del paquete es `Plugins/PGXCamera/PGXCamera.uplugin`.
