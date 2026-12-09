# PGXCrafting

[English](README.md) · **Español** · [Catálogo de plugins](../catalog.es.md)

Registro de recetas, validación, simulación y ciclo de trabajos.

## Arquitectura: módulos y dependencias

![PGXCrafting: 2 módulos declarados y 1 dependencia de plugin habilitada en su descriptor. No es un orden de ejecución.](../../diagrams/es/pgxcrafting.svg)

[Ampliar el diagrama](../../diagrams/es/pgxcrafting.svg) · [Fuente Mermaid editable](../../diagrams/es/pgxcrafting.mmd)

Una línea continua identifica un módulo del descriptor y su tipo Unreal; la discontinua identifica una dependencia de plugin habilitada. No son llamadas ni un orden de ejecución.

| Módulo | Tipo Unreal | Fase declarada |
|---|---|---|
| `PGXCraftingRuntime` | Runtime | Default |
| `PGXCraftingEditor` | Editor | Default |

Dependencias de plugin: `PGXCore`.

## Alcance y límites

No modifica el inventario ni entrega resultados de gameplay por sí solo.

## Puntos de entrada

Rutas relativas a la raíz del proyecto o del paquete de fuentes:

- `UPGXCraftingSubsystem` — `Plugins/PGXCrafting/Source/PGXCraftingRuntime/Public/PGXCraftingSubsystem.h`.
- `UPGXCraftingBlueprintLibrary` — `Plugins/PGXCrafting/Source/PGXCraftingRuntime/Public/PGXCraftingBlueprintLibrary.h`.

Referencia avanzada: [PGXCrafting](../../../ai/plugins/PGXCrafting.md). El descriptor del paquete es `Plugins/PGXCrafting/PGXCrafting.uplugin`.
