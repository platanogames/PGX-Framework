# PGXVehicles

[English](README.md) · **Español** · [Catálogo de plugins](../catalog.es.md)

Registro y estado de vehículos: reclamar, aparcar, repostar y reparar.

## Arquitectura: módulos y dependencias

![PGXVehicles: 2 módulos declarados y 1 dependencia de plugin habilitada en su descriptor. No es un orden de ejecución.](../../diagrams/es/pgxvehicles.svg)

[Ampliar el diagrama](../../diagrams/es/pgxvehicles.svg) · [Fuente Mermaid editable](../../diagrams/es/pgxvehicles.mmd)

Una línea continua identifica un módulo del descriptor y su tipo Unreal; la discontinua identifica una dependencia de plugin habilitada. No son llamadas ni un orden de ejecución.

| Módulo | Tipo Unreal | Fase declarada |
|---|---|---|
| `PGXVehiclesRuntime` | Runtime | Default |
| `PGXVehiclesEditor` | Editor | Default |

Dependencias de plugin: `PGXCore`.

## Alcance y límites

No implementa conducción, física ni vinculación con el mundo.

## Puntos de entrada

Rutas relativas a la raíz del proyecto o del paquete de fuentes:

- `UPGXVehiclesSubsystem` — `Plugins/PGXVehicles/Source/PGXVehiclesRuntime/Public/PGXVehiclesSubsystem.h`.

Referencia avanzada: [PGXVehicles](../../../ai/plugins/PGXVehicles.md). El descriptor del paquete es `Plugins/PGXVehicles/PGXVehicles.uplugin`.
