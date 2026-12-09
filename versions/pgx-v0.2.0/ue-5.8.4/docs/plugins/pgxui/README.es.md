# PGXUI

[English](README.md) · **Español** · [Catálogo de plugins](../catalog.es.md)

Estado de la pila de pantallas, notificaciones y pool de widgets.

## Arquitectura: módulos y dependencias

![PGXUI: 2 módulos declarados y 1 dependencia de plugin habilitada en su descriptor. No es un orden de ejecución.](../../diagrams/es/pgxui.svg)

[Ampliar el diagrama](../../diagrams/es/pgxui.svg) · [Fuente Mermaid editable](../../diagrams/es/pgxui.mmd)

Una línea continua identifica un módulo del descriptor y su tipo Unreal; la discontinua identifica una dependencia de plugin habilitada. No son llamadas ni un orden de ejecución.

| Módulo | Tipo Unreal | Fase declarada |
|---|---|---|
| `PGXUIRuntime` | Runtime | Default |
| `PGXUIEditor` | Editor | Default |

Dependencias de plugin: `PGXCore`.

## Alcance y límites

No crea ni presenta automáticamente widgets de UMG.

## Puntos de entrada

Rutas relativas a la raíz del proyecto o del paquete de fuentes:

- `UPGXUISubsystem` — `Plugins/PGXUI/Source/PGXUIRuntime/Public/PGXUISubsystem.h`.
- `UPGXUIBlueprintLibrary` — `Plugins/PGXUI/Source/PGXUIRuntime/Public/PGXUIBlueprintLibrary.h`.
- `UPGXUITestUtility` — `Plugins/PGXUI/Source/PGXUIRuntime/Public/PGXUITestUtility.h`.

Referencia avanzada: [PGXUI](../../../ai/plugins/PGXUI.md). El descriptor del paquete es `Plugins/PGXUI/PGXUI.uplugin`.
