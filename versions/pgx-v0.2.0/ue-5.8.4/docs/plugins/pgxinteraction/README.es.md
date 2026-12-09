# PGXInteraction

[English](README.md) · **Español** · [Catálogo de plugins](../catalog.es.md)

Registro explícito y selección de objetivos, indicaciones y ciclo de acciones.

## Arquitectura: módulos y dependencias

![PGXInteraction: 2 módulos declarados y 1 dependencia de plugin habilitada en su descriptor. No es un orden de ejecución.](../../diagrams/es/pgxinteraction.svg)

[Ampliar el diagrama](../../diagrams/es/pgxinteraction.svg) · [Fuente Mermaid editable](../../diagrams/es/pgxinteraction.mmd)

Una línea continua identifica un módulo del descriptor y su tipo Unreal; la discontinua identifica una dependencia de plugin habilitada. No son llamadas ni un orden de ejecución.

| Módulo | Tipo Unreal | Fase declarada |
|---|---|---|
| `PGXInteractionRuntime` | Runtime | Default |
| `PGXInteractionEditor` | Editor | Default |

Dependencias de plugin: `PGXCore`.

## Alcance y límites

No detecta objetivos automáticamente mediante trazas o solapes.

## Puntos de entrada

Rutas relativas a la raíz del proyecto o del paquete de fuentes:

- `UPGXInteractionComponent` — `Plugins/PGXInteraction/Source/PGXInteractionRuntime/Public/PGXInteractionComponent.h`.
- `UPGXInteractionBlueprintLibrary` — `Plugins/PGXInteraction/Source/PGXInteractionRuntime/Public/PGXInteractionBlueprintLibrary.h`.

Referencia avanzada: [PGXInteraction](../../../ai/plugins/PGXInteraction.md). El descriptor del paquete es `Plugins/PGXInteraction/PGXInteraction.uplugin`.
