# PGXLoading

[English](README.md) · **Español** · [Catálogo de plugins](../catalog.es.md)

Presentación de carga, streaming y seguimiento de progreso.

## Arquitectura: módulos y dependencias

![PGXLoading: 2 módulos declarados y 1 dependencia de plugin habilitada en su descriptor. No es un orden de ejecución.](../../diagrams/es/pgxloading.svg)

[Ampliar el diagrama](../../diagrams/es/pgxloading.svg) · [Fuente Mermaid editable](../../diagrams/es/pgxloading.mmd)

Una línea continua identifica un módulo del descriptor y su tipo Unreal; la discontinua identifica una dependencia de plugin habilitada. No son llamadas ni un orden de ejecución.

| Módulo | Tipo Unreal | Fase declarada |
|---|---|---|
| `PGXLoadingRuntime` | Runtime | Default |
| `PGXLoadingEditor` | Editor | Default |

Dependencias de plugin: `PGXCore`.

## Alcance y límites

No se da por comprobada la cobertura de todas las plataformas empaquetadas.

## Puntos de entrada

Rutas relativas a la raíz del proyecto o del paquete de fuentes:

- `UPGXLevelFlowSubsystem` — `Plugins/PGXLoading/Source/PGXLoadingRuntime/Public/PGXLevelFlowSubsystem.h`.
- `UPGXLoadingSubsystem` — `Plugins/PGXLoading/Source/PGXLoadingRuntime/Public/PGXLoadingSubsystem.h`.
- `UPGXLevelFlowBlueprintLibrary` — `Plugins/PGXLoading/Source/PGXLoadingRuntime/Public/PGXLevelFlowBlueprintLibrary.h`.

Referencia avanzada: [PGXLoading](../../../ai/plugins/PGXLoading.md). El descriptor del paquete es `Plugins/PGXLoading/PGXLoading.uplugin`.
