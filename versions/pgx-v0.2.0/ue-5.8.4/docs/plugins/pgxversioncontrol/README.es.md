# PGXVersionControl

[English](README.md) · **Español** · [Catálogo de plugins](../catalog.es.md)

Changelists, validaciones e inspección sobre el control de versiones de Unreal.

## Arquitectura: módulos y dependencias

![PGXVersionControl: 1 módulo declarado y 1 dependencia de plugin habilitada en su descriptor. No es un orden de ejecución.](../../diagrams/es/pgxversioncontrol.svg)

[Ampliar el diagrama](../../diagrams/es/pgxversioncontrol.svg) · [Fuente Mermaid editable](../../diagrams/es/pgxversioncontrol.mmd)

Una línea continua identifica un módulo del descriptor y su tipo Unreal; la discontinua identifica una dependencia de plugin habilitada. No son llamadas ni un orden de ejecución.

| Módulo | Tipo Unreal | Fase declarada |
|---|---|---|
| `PGXVersionControlEditor` | Editor | Default |

Dependencias de plugin: `PGXCore`.

## Alcance y límites

El comportamiento depende del proveedor activo de Unreal.

## Puntos de entrada

Rutas relativas a la raíz del proyecto o del paquete de fuentes:

- `UPGXSourceControlSubsystem` — `Plugins/PGXVersionControl/Source/PGXVersionControlEditor/Public/PGXSourceControlSubsystem.h`.
- `UPGXVersionControlSettings` — `Plugins/PGXVersionControl/Source/PGXVersionControlEditor/Public/PGXVersionControlSettings.h`.

Referencia avanzada: [PGXVersionControl](../../../ai/plugins/PGXVersionControl.md). El descriptor del paquete es `Plugins/PGXVersionControl/PGXVersionControl.uplugin`.
