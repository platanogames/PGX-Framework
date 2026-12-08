# PGXTrade

[English](README.md) · **Español** · [Catálogo de plugins](../catalog.es.md)

Ofertas, reputación, promesas y registro de transacciones.

## Arquitectura: módulos y dependencias

![PGXTrade: 2 módulos declarados y 1 dependencia de plugin habilitada en su descriptor. No es un orden de ejecución.](../../diagrams/es/pgxtrade.svg)

[Ampliar el diagrama](../../diagrams/es/pgxtrade.svg) · [Fuente Mermaid editable](../../diagrams/es/pgxtrade.mmd)

Una línea continua identifica un módulo del descriptor y su tipo Unreal; la discontinua identifica una dependencia de plugin habilitada. No son llamadas ni un orden de ejecución.

| Módulo | Tipo Unreal | Fase declarada |
|---|---|---|
| `PGXTradeRuntime` | Runtime | Default |
| `PGXTradeEditor` | Editor | Default |

Dependencias de plugin: `PGXCore`.

## Alcance y límites

No transfiere objetos ni moneda de sistemas externos.

## Puntos de entrada

Rutas relativas a la raíz del proyecto o del paquete de fuentes:

- `UPGXTradeSubsystem` — `Plugins/PGXTrade/Source/PGXTradeRuntime/Public/PGXTradeSubsystem.h`.
- `UPGXTradeBlueprintLibrary` — `Plugins/PGXTrade/Source/PGXTradeRuntime/Public/PGXTradeBlueprintLibrary.h`.
- `UPGXTradeTestUtility` — `Plugins/PGXTrade/Source/PGXTradeRuntime/Public/PGXTradeTestUtility.h`.

Referencia avanzada: [PGXTrade](../../../ai/plugins/PGXTrade.md). El descriptor del paquete es `Plugins/PGXTrade/PGXTrade.uplugin`.
