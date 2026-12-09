# PGXColony

[English](README.md) · **Español** · [Catálogo de plugins](../catalog.es.md)

Registro de supervivientes, identificadores, configuración y etiquetas.

## Arquitectura: módulos y dependencias

![PGXColony: 1 módulo declarado y 1 dependencia de plugin habilitada en su descriptor. No es un orden de ejecución.](../../diagrams/es/pgxcolony.svg)

[Ampliar el diagrama](../../diagrams/es/pgxcolony.svg) · [Fuente Mermaid editable](../../diagrams/es/pgxcolony.mmd)

Una línea continua identifica un módulo del descriptor y su tipo Unreal; la discontinua identifica una dependencia de plugin habilitada. No son llamadas ni un orden de ejecución.

| Módulo | Tipo Unreal | Fase declarada |
|---|---|---|
| `PGXColonyRuntime` | Runtime | Default |

Dependencias de plugin: `PGXCore`.

## Alcance y límites

No simula asentamientos, necesidades ni trabajos.

## Puntos de entrada

Rutas relativas a la raíz del proyecto o del paquete de fuentes:

- `UPGXColonySubsystem` — `Plugins/PGXColony/Source/PGXColonyRuntime/Public/PGXColonySubsystem.h`.
- `UPGXColonyTestUtility` — `Plugins/PGXColony/Source/PGXColonyRuntime/Public/PGXColonyTestUtility.h`.
- `UPGXColonySettings` — `Plugins/PGXColony/Source/PGXColonyRuntime/Public/PGXColonySettings.h`.

Referencia avanzada: [PGXColony](../../../ai/plugins/PGXColony.md). El descriptor del paquete es `Plugins/PGXColony/PGXColony.uplugin`.
