# PGXSpawn

[English](README.md) · **Español** · [Catálogo de plugins](../catalog.es.md)

Creación y pooling de actores, solicitudes, presupuestos y contabilidad de oleadas.

## Arquitectura: módulos y dependencias

![PGXSpawn: 2 módulos declarados y 1 dependencia de plugin habilitada en su descriptor. No es un orden de ejecución.](../../diagrams/es/pgxspawn.svg)

[Ampliar el diagrama](../../diagrams/es/pgxspawn.svg) · [Fuente Mermaid editable](../../diagrams/es/pgxspawn.mmd)

Una línea continua identifica un módulo del descriptor y su tipo Unreal; la discontinua identifica una dependencia de plugin habilitada. No son llamadas ni un orden de ejecución.

| Módulo | Tipo Unreal | Fase declarada |
|---|---|---|
| `PGXSpawnRuntime` | Runtime | Default |
| `PGXSpawnEditor` | Editor | Default |

Dependencias de plugin: `PGXCore`.

## Alcance y límites

La selección de puntos, el registro de volúmenes y varias condiciones no están completos.

## Puntos de entrada

Rutas relativas a la raíz del proyecto o del paquete de fuentes:

- `UPGXSpawnSubsystem` — `Plugins/PGXSpawn/Source/PGXSpawnRuntime/Public/PGXSpawnSubsystem.h`.
- `UPGXSpawnBlueprintLibrary` — `Plugins/PGXSpawn/Source/PGXSpawnRuntime/Public/UPGXSpawnBlueprintLibrary.h`.
- `UPGXSpawnSettings` — `Plugins/PGXSpawn/Source/PGXSpawnRuntime/Public/PGXSpawnSettings.h`.

Referencia avanzada: [PGXSpawn](../../../ai/plugins/PGXSpawn.md). El descriptor del paquete es `Plugins/PGXSpawn/PGXSpawn.uplugin`.
