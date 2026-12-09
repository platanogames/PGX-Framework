# PGXMGOS

[English](README.md) · **Español** · [Catálogo de plugins](../catalog.es.md)

Observación de la recolección de basura, instantáneas y líneas base por clase.

## Arquitectura: módulos y dependencias

![PGXMGOS: 2 módulos declarados y 1 dependencia de plugin habilitada en su descriptor. No es un orden de ejecución.](../../diagrams/es/pgxmgos.svg)

[Ampliar el diagrama](../../diagrams/es/pgxmgos.svg) · [Fuente Mermaid editable](../../diagrams/es/pgxmgos.mmd)

Una línea continua identifica un módulo del descriptor y su tipo Unreal; la discontinua identifica una dependencia de plugin habilitada. No son llamadas ni un orden de ejecución.

| Módulo | Tipo Unreal | Fase declarada |
|---|---|---|
| `PGXMGOSRuntime` | Runtime | Default |
| `PGXMGOSEditor` | Editor | Default |

Dependencias de plugin: `PGXCore`.

## Alcance y límites

No sustituye al perfilado del motor.

## Puntos de entrada

Rutas relativas a la raíz del proyecto o del paquete de fuentes:

- `UPGXGCObserverSubsystem` — `Plugins/PGXMGOS/Source/PGXMGOSRuntime/Public/PGXGCObserverSubsystem.h`.
- `UPGXMGOSBlueprintLibrary` — `Plugins/PGXMGOS/Source/PGXMGOSRuntime/Public/PGXMGOSBlueprintLibrary.h`.
- `UPGXMGOSTestUtility` — `Plugins/PGXMGOS/Source/PGXMGOSRuntime/Public/PGXMGOSTestUtility.h`.

Referencia avanzada: [PGXMGOS](../../../ai/plugins/PGXMGOS.md). El descriptor del paquete es `Plugins/PGXMGOS/PGXMGOS.uplugin`.
