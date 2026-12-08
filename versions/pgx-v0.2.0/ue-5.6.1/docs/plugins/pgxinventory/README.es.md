# PGXInventory

[English](README.md) · **Español** · [Catálogo de plugins](../catalog.es.md)

Añadir, retirar, apilar y transferir objetos con límites de peso y slots.

## Arquitectura: módulos y dependencias

![PGXInventory: 2 módulos declarados y 1 dependencia de plugin habilitada en su descriptor. No es un orden de ejecución.](../../diagrams/es/pgxinventory.svg)

[Ampliar el diagrama](../../diagrams/es/pgxinventory.svg) · [Fuente Mermaid editable](../../diagrams/es/pgxinventory.mmd)

Una línea continua identifica un módulo del descriptor y su tipo Unreal; la discontinua identifica una dependencia de plugin habilitada. No son llamadas ni un orden de ejecución.

| Módulo | Tipo Unreal | Fase declarada |
|---|---|---|
| `PGXInventoryRuntime` | Runtime | Default |
| `PGXInventoryEditor` | Editor | PostEngineInit |

Dependencias de plugin: `PGXCore`.

## Alcance y límites

No incorpora persistencia, replicación ni equipamiento.

## Puntos de entrada

Rutas relativas a la raíz del proyecto o del paquete de fuentes:

- `UPGXInventorySubsystem` — `Plugins/PGXInventory/Source/PGXInventoryRuntime/Public/PGXInventorySubsystem.h`.
- `UPGXInventoryComponent` — `Plugins/PGXInventory/Source/PGXInventoryRuntime/Public/PGXInventoryComponent.h`.
- `UPGXInventoryBlueprintLibrary` — `Plugins/PGXInventory/Source/PGXInventoryRuntime/Public/PGXInventoryBlueprintLibrary.h`.

Referencia avanzada: [PGXInventory](../../../ai/plugins/PGXInventory.md). El descriptor del paquete es `Plugins/PGXInventory/PGXInventory.uplugin`.
